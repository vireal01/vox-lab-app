#include "pico.hpp"
#include "controls.hpp"

#include <algorithm>
#include <locale>
#include <sstream>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <map>
#include <stdexcept>
#include <type_traits>

#include "transport/wav_header.hpp"

namespace {
using namespace voice_experiment;
constexpr std::uint32_t sample_rate = 16000;
constexpr std::size_t max_frames = 30 * sample_rate;

struct Arguments {
    std::map<std::string, std::string, std::less<>> values;

    auto reader(std::string prefix = {}) {
        return [this, prefix = std::move(prefix)](const char*, const char* key,
                                                   auto& field, auto lo, auto hi, auto) {
            const auto arg = values.find(prefix + key);
            if (arg == values.end()) return;
            using Type = std::remove_reference_t<decltype(field)>;
            // Parse against decimal UI bounds, then convert to the native type.
            double parsed = 0;
            const auto& input = arg->second;
            std::istringstream number(input);
            number.imbue(std::locale::classic());
            if (!(number >> std::noskipws >> parsed) || !number.eof() ||
                !std::isfinite(parsed) || parsed < lo || parsed > hi ||
                (!std::is_floating_point_v<Type> && std::trunc(parsed) != parsed)) {
                throw std::runtime_error("Invalid value for " + arg->first);
            }
            field = static_cast<Type>(parsed);
            values.erase(arg);
        };
    }

    void check_empty() const {
        if (!values.empty()) throw std::runtime_error("Unsupported control: " + values.begin()->first);
    }
};

const char* plan_error(PlanStatus status) {
    switch (status) {
        case PlanStatus::unsupported_word: return "Phrase contains a word or phoneme unsupported by Rhythm.";
        case PlanStatus::no_fit: return "Phrase does not fit the grid. Try more beats, a different pattern or a different BPM.";
        case PlanStatus::capacity_exceeded: return "Phrase or rhythm exceeds the render limits.";
        default: return "Invalid rhythm settings.";
    }
}

std::vector<std::string> analyze(const std::string& text, bool rhythm, bool uses_phones,
                                 AnalyzedPhrase& phrase) {
    std::vector<std::string> phones;
    if (rhythm) {
        const auto status = analyze_phrase(text, phrase);
        if (status != PlanStatus::ok) throw std::runtime_error(plan_error(status));
        for (const auto& phone : phrase.phones) phones.emplace_back(phone.name());
    } else if (uses_phones) {
        phones = natural_phonemes(text);
    }
    return phones;
}

std::string render(std::string_view engine, std::string_view mode,
                   const std::string& resources, const std::string& text,
                   const std::vector<std::string>& controls) {
    const bool formant = engine == "formant", psola = engine == "psola", rhythm = mode == "rhythm";
    if (!formant && !psola && engine != "pico" && engine != "diphone")
        throw std::runtime_error("Unknown engine.");
    if ((!rhythm && mode != "free") || (rhythm && !formant && !psola))
        throw std::runtime_error("Rhythm requires Formant or PSOLA.");
    if (text.find_first_not_of(" \t\r\n") == text.npos ||
        text.size() > (engine == "pico" ? 127 : 511) || text.find('\0') != text.npos)
        throw std::runtime_error("Phrase is empty or exceeds the engine limit.");

    Arguments args;
    for (const auto& param : controls) {
        const auto sep = param.find('=');
        if (sep == param.npos || !args.values.emplace(param.substr(0, sep), param.substr(sep + 1)).second)
            throw std::runtime_error("Invalid or duplicate control.");
    }
    AnalyzedPhrase analyzed;
    auto phones = analyze(text, rhythm, formant || psola, analyzed);

    std::vector<std::int16_t> pcm(max_frames);
    RenderResult result;
    if (formant || psola) {
        FormantVoiceConfig voice;
        PhonemeParams phrase;
        if (formant) formant_fields(voice, args.reader());
        phone_fields(phrase, args.reader());
        std::vector<PhonemeParams> params(phones.size(), phrase);
        for (std::size_t i = 0; i < params.size(); ++i) {
            phone_fields(params[i], args.reader("phone." + std::to_string(i) + "."));
            if (!supports_modifier(params[i].modifier, formant, rhythm))
                throw std::runtime_error("Modifier unavailable for this engine or mode.");
        }
        const auto kind = formant ? Vocoder::formant : Vocoder::psola;
        if (rhythm) {
            RhythmConfig config;
            rhythm_fields(config, args.reader("rhythm."));
            args.check_empty();
            SpeechPlan plan;
            const auto profile = duration_profile(formant ? DurationEngine::formant : DurationEngine::psola);
            const auto status = schedule(analyzed, config, profile, sample_rate, pcm.size(), plan);
            if (status != PlanStatus::ok) throw std::runtime_error(plan_error(status));
            result = render_tools(kind, analyzed, plan, phrase, pcm, nullptr, nullptr, nullptr, &voice, params);
        } else {
            args.check_empty();
            result = render_tools(kind, text, phrase.pitch_hz, phrase.speed, pcm, params, nullptr, &voice);
        }
    } else if (engine == "pico") {
        speech::SynthesisConfig config;
        pico_fields(config, args.reader());
        args.check_empty();
        result = render_pico(resources, text, config, pcm);
    } else {
        Concatenation settings;
        concat_fields(settings, args.reader());
        args.check_empty();
        result = render_diphone(text, settings, pcm);
    }
    if (!result.ok) throw std::runtime_error("Engine could not render the phrase within the audio or timing limits.");
    const auto header = wav::make_header(sample_rate, result.samples * sizeof(std::int16_t));
    std::string result_wav(reinterpret_cast<const char*>(&header), sizeof(header));
    result_wav.append(reinterpret_cast<const char*>(pcm.data()), header.data_bytes);
    return result_wav;
}
}  // namespace

std::string render_voice(const std::string& engine, const std::string& mode,
                         const std::string& resources, const std::string& text,
                         const std::vector<std::string>& controls) {
    return render(engine, mode, resources, text, controls);
}


std::string analyze_voice(const std::string& text, bool rhythm) {
    if (text.empty() || text.size() > 511 || text.find('\0') != text.npos)
        throw std::runtime_error("Phrase is empty or exceeds the engine limit.");
    voice_experiment::AnalyzedPhrase phrase;
    std::string result;
    for (const auto& phone : analyze(text, rhythm, true, phrase)) {
        if (!result.empty()) result += '\n';
        result += phone;
    }
    return result;
}
