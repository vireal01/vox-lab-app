#include "experiment_tools.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

#include "TinyTTSTools/Vocoder/FormantVocoder.h"
#include "TinyTTSTools/SoundDictionary/ArpabetWAVDictionary.h"
#include "TinyTTSTools/Vocoder/PSOLAVocoder.h"
#include "TinyTTSTools/Vocoder/PhonemeVocoder.h"

namespace voice_experiment {
namespace {

class PcmSink final : public Print {
public:
    static constexpr std::size_t kSamplesBetweenYields = 1024;

    PcmSink(std::span<std::int16_t> output, unsigned copies,
            RenderYield yield = nullptr, void* yield_context = nullptr)
        : output_(output), copies_(copies), yield_(yield), yield_context_(yield_context) {}

    size_t write(const uint8_t* bytes, size_t size) override {
        if (size % sizeof(std::int16_t) || size / sizeof(std::int16_t) >
                (output_.size() - used_) / copies_) {
            overflow_ = true;
            return 0;
        }
        for (std::size_t i = 0; i < size; i += sizeof(std::int16_t)) {
            std::int16_t sample;
            std::memcpy(&sample, bytes + i, sizeof(sample));
            for (unsigned j = 0; j < copies_; ++j) output_[used_++] = sample;
        }
        if (yield_) {
            samples_since_yield_ += size / sizeof(std::int16_t) * copies_;
            if (samples_since_yield_ >= kSamplesBetweenYields) {
                samples_since_yield_ %= kSamplesBetweenYields;
                yield_(yield_context_);
            }
        }
        return size;
    }

    std::size_t samples() const { return used_; }
    bool overflow() const { return overflow_; }
private:
    std::span<std::int16_t> output_;
    unsigned copies_;
    RenderYield yield_;
    void* yield_context_;
    std::size_t used_ = 0;
    std::size_t samples_since_yield_ = 0;
    bool overflow_ = false;
};

bool valid(PhonemeParams p) {
    return std::isfinite(p.pitch_hz) && p.pitch_hz >= 0 &&
           std::isfinite(p.speed) && p.speed >= 0.5f && p.speed <= 2.0f &&
           std::isfinite(p.volume) && p.volume >= 0 && p.volume <= 1 &&
           std::isfinite(p.voicing) && p.voicing >= 0 && p.voicing <= 1 &&
           std::isfinite(p.f0_start_ratio) && p.f0_start_ratio > 0 &&
           std::isfinite(p.f0_mid_ratio) && p.f0_mid_ratio > 0 &&
           std::isfinite(p.f0_end_ratio) && p.f0_end_ratio > 0 &&
           p.modifier <= static_cast<std::uint8_t>(PhonemeModifier::TONE_CHECKED);
}

PhonemeSynthesisParams native_params(PhonemeParams params) {
    PhonemeSynthesisParams native;
    native.pitchHz = params.pitch_hz;
    native.speed = params.speed;
    native.durationMs = params.duration_ms;
    native.volume = params.volume;
    native.voicing = params.voicing;
    native.f0StartRatio = params.f0_start_ratio;
    native.f0MidRatio = params.f0_mid_ratio;
    native.f0EndRatio = params.f0_end_ratio;
    native.modifier = static_cast<PhonemeModifier>(params.modifier);
    return native;
}

RenderResult render(VocoderBase& synth, PcmSink& sink, std::string_view text,
                    PhonemeParams phrase, std::span<const PhonemeParams> overrides,
                    VisemeTimeline* timeline) {
    const auto phonemes = natural_phonemes(text);
    if (phonemes.empty() || (!overrides.empty() && overrides.size() != phonemes.size())) return {};
    std::vector<PhonemeSynthesisParams> params;
    params.reserve(phonemes.size());
    for (std::size_t i = 0; i < phonemes.size(); ++i) {
        const auto p = overrides.empty() ? phrase : overrides[i];
        if (!valid(p)) return {};
        params.push_back(native_params(p));
    }
    bool success = true;
    if (timeline) timeline->clear();
    for (std::size_t i = 0; i < phonemes.size(); ++i) {
        if (timeline && !timeline->append(static_cast<std::uint32_t>(sink.samples()), viseme_for(phonemes[i]))) {
            timeline->clear();
            timeline = nullptr;
        }
        // This is the same per-phone call sequence used by VocoderBase's
        // sayPhonemesWithParams() implementation. It preserves the production
        // renderer state and captures boundaries from its actual output.
        if (!synth.sayPhoneme(PhonemeType::ARPAbet, phonemes[i], sink, params[i])) success = false;
    }
    if (timeline) timeline->append(static_cast<std::uint32_t>(sink.samples()), Viseme::closed);
    return {success && !sink.overflow() && sink.samples() > 0, sink.samples()};
}

void fade_edge(std::span<std::int16_t> pcm, bool fade_in) {
    const auto frames = std::min<std::size_t>(16, pcm.size());
    for (std::size_t i = 0; i < frames; ++i) {
        auto& sample = pcm[fade_in ? i : pcm.size() - i - 1];
        sample = static_cast<std::int32_t>(sample) * static_cast<int>(i) /
                 static_cast<int>(frames);
    }
}

RenderResult render_plan(VocoderBase& synth, unsigned copies, const AnalyzedPhrase& phrase,
                         const SpeechPlan& plan, PhonemeParams params,
                         std::span<std::int16_t> output, RenderYield yield,
                         void* yield_context, VisemeTimeline* timeline,
                         std::span<const PhonemeParams> overrides) {
    std::array<std::uint32_t, kMaxRhythmPhones> actual_starts{};
    std::uint32_t cursor = 0;
    std::size_t next_phone = 0;
    bool previous_rest = false;
    for (std::size_t e = 0; e < plan.events.size(); ++e) {
        const auto event = plan.events[e];
        if (event.start_sample != cursor || event.end_sample <= cursor ||
            event.end_sample > plan.total_samples || event.begin_phone != next_phone ||
            event.end_phone < event.begin_phone || event.end_phone > plan.phones.size()) return {};
        const auto target = event.end_sample - cursor;
        const bool rest = event.begin_phone == event.end_phone;
        if (rest) {
            std::ranges::fill(output.subspan(cursor, target), 0);
            if (timeline && !timeline->append(cursor, Viseme::closed)) return {};
            if (yield) yield(yield_context);
        } else {
            // Permit only a local correction of at most 3%. Keep all
            // synthesized audio, including any excess before compression.
            const auto tolerance = target * std::uint64_t{3} / 100;
            const auto capacity = std::min<std::size_t>(output.size() - cursor, target + tolerance);
            PcmSink sink(output.subspan(cursor, capacity), copies, yield, yield_context);
            auto planned_offset = cursor;
            for (auto i = event.begin_phone; i < event.end_phone; ++i) {
                const auto phone = plan.phones[i];
                if (!phone.duration_ms || phone.start_sample != planned_offset ||
                    phone.end_sample <= planned_offset || phone.end_sample > event.end_sample) return {};
                planned_offset = phone.end_sample;
                actual_starts[i] = sink.samples();
                auto native = native_params(overrides.empty() ? params : overrides[i]);
                native.speed = 1;
                native.durationMs = phone.duration_ms;
                if (!synth.sayPhoneme(PhonemeType::ARPAbet, phrase.phones[i].symbol.data(), sink, native) ||
                    sink.overflow() || sink.samples() == actual_starts[i]) return {};
            }
            const auto actual = sink.samples();
            if (planned_offset != event.end_sample || actual + tolerance < target) return {};
            auto pcm = output.subspan(cursor, target);
            if (actual > target) {
                for (std::uint32_t i = 0; i < target; ++i) {
                    const auto numerator = std::uint64_t{i} * (actual - 1);
                    const auto lo = numerator / (target - 1);
                    const auto fraction = static_cast<std::int64_t>(numerator % (target - 1));
                    const auto hi = std::min<std::size_t>(lo + 1, actual - 1);
                    pcm[i] = (std::int64_t{output[cursor + lo]} * (target - 1 - fraction) +
                              std::int64_t{output[cursor + hi]} * fraction) / (target - 1);
                }
            }
            const auto voiced_size = std::min<std::size_t>(target, actual);
            if (previous_rest) fade_edge(pcm.first(voiced_size), true);
            const bool following_rest = e + 1 < plan.events.size() &&
                plan.events[e + 1].begin_phone == plan.events[e + 1].end_phone;
            if (following_rest || actual < target) fade_edge(pcm.first(voiced_size), false);
            if (actual < target) std::ranges::fill(pcm.subspan(actual), 0);
            if (timeline) {
                for (auto i = event.begin_phone; i < event.end_phone; ++i) {
                    auto offset = actual_starts[i];
                    if (actual > target) offset = std::uint64_t{offset} * target / actual;
                    if (!timeline->append(cursor + offset, viseme_for(phrase.phones[i].name()))) return {};
                }
                if (actual < target && !timeline->append(cursor + actual, Viseme::closed)) return {};
            }
        }
        next_phone = event.end_phone;
        cursor = event.end_sample;
        previous_rest = rest;
    }
    if (cursor != plan.total_samples || next_phone != plan.phones.size()) return {};
    if (timeline && !timeline->append(cursor, Viseme::closed)) return {};
    return {true, cursor};
}

class StreamSink final : public Print {
public:
    StreamSink(PcmWriter writer, void* context, unsigned copies)
        : writer_(writer), context_(context), copies_(copies) {}
    size_t write(const uint8_t* bytes, size_t size) override {
        if (stopped_ || size % sizeof(std::int16_t)) { stopped_ = true; return 0; }
        for (std::size_t i = 0; i < size; i += sizeof(std::int16_t)) {
            std::int16_t sample;
            std::memcpy(&sample, bytes + i, sizeof(sample));
            for (unsigned j = 0; j < copies_; ++j) {
                chunk_[used_++] = sample;
                if (used_ == chunk_.size() && !flush()) return 0;
            }
        }
        return size;
    }
    bool flush() {
        if (!used_) return !stopped_;
        if (!writer_(context_, std::span<const std::int16_t>(chunk_.data(), used_))) {
            stopped_ = true; used_ = 0; return false;
        }
        samples_ += used_; used_ = 0; return true;
    }
    bool stopped() const { return stopped_; }
    std::size_t samples() const { return samples_; }
private:
    PcmWriter writer_;
    void* context_;
    unsigned copies_;
    std::array<std::int16_t, 160> chunk_{};  // 10 ms at 16 kHz.
    std::size_t used_ = 0;
    std::size_t samples_ = 0;
    bool stopped_ = false;
};

StreamResult stream(VocoderBase& synth, StreamSink& sink, std::string_view text,
                    ControlReader controls, void* context) {
    // Bound input before G2P; the upstream vocoders allocate their own
    // per-phoneme working buffers, so this does not bound total heap usage.
    if (text.empty() || text.size() > 127) return {};
    const auto phonemes = natural_phonemes(text);
    if (phonemes.empty() || phonemes.size() > 256) return {};
    StreamResult result;
    for (std::size_t i = 0; i < phonemes.size(); ++i) {
        const auto p = controls(context, i, phonemes[i].c_str());
        if (!valid(p)) return result;
        const auto native = native_params(p);
        if (!synth.sayPhoneme(PhonemeType::ARPAbet, phonemes[i], sink, native)) return result;
        if (!sink.flush()) { result.cancelled = true; result.samples = sink.samples(); return result; }
        ++result.phonemes;
    }
    result.ok = true;
    result.samples = sink.samples();
    return result;
}

}  // namespace

RenderResult render_tools(Vocoder vocoder, std::string_view text, float pitch_hz,
                          float speed, std::span<std::int16_t> output,
                          std::span<const PhonemeParams> overrides,
                          VisemeTimeline* visemes, const FormantVoiceConfig* voice) {
    const PhonemeParams phrase{pitch_hz, speed, 0};
    if (text.empty() || output.empty() || !valid(phrase)) return {};
    if (vocoder == Vocoder::formant) {
        PcmSink sink(output, 1);
        FormantVocoder synth(16000);
        if (voice) synth.setVoiceConfig(*voice);
        return render(synth, sink, text, phrase, overrides, visemes);
    }
    if (vocoder == Vocoder::phoneme) {
        if (!overrides.empty() || pitch_hz != 0) return {};
        PhonemeVocoder synth(ArpabetWAVDictionary);
        return render_concatenated(synth, synth.sampleRate(), text, phrase, output);
    }
    if (vocoder == Vocoder::psola) {
        PcmSink sink(output, 2);
        PSOLAVocoder synth(ArpabetWAVDictionary);
        return render(synth, sink, text, phrase, overrides, visemes);
    }
    return {};
}

RenderResult render_concatenated(ConcatenatedAudioVocoder& synth, unsigned sample_rate, std::string_view text,
                                 PhonemeParams params, std::span<std::int16_t> output,
                                 RenderYield yield) {
    if (!valid(params) || output.empty() || (sample_rate != 8000 && sample_rate != 16000))
        return {};
    PcmSink sink(output, 16000 / sample_rate, yield);
    const auto phonemes = natural_phonemes(text);
    if (phonemes.empty()) return {};
    std::string sequence;
    for (const auto& phoneme : phonemes) {
        if (!sequence.empty()) sequence += ' ';
        sequence += phoneme;
    }
    const bool ok = synth.sayPhoneme(PhonemeType::ARPAbet, sequence, sink, native_params(params));
    return {ok && !sink.overflow() && sink.samples() > 0, sink.samples()};
}

RenderResult render_tools(Vocoder vocoder, std::string_view text,
                          PhonemeParams params, std::span<std::int16_t> output,
                          RenderYield yield, void* yield_context, VisemeTimeline* visemes,
                          const FormantVoiceConfig* voice) {
    if (text.empty() || output.empty() || !valid(params)) return {};
    if (vocoder == Vocoder::formant) {
        PcmSink sink(output, 1, yield, yield_context);
        FormantVocoder synth(16000);
        if (voice) synth.setVoiceConfig(*voice);
        return render(synth, sink, text, params, {}, visemes);
    }
    if (vocoder == Vocoder::psola) {
        PcmSink sink(output, 2, yield, yield_context);
        PSOLAVocoder synth(ArpabetWAVDictionary);
        return render(synth, sink, text, params, {}, visemes);
    }
    return {};
}

RenderResult render_tools(Vocoder vocoder, const AnalyzedPhrase& phrase,
                          const SpeechPlan& plan, PhonemeParams params,
                          std::span<std::int16_t> output, RenderYield yield,
                          void* yield_context, VisemeTimeline* visemes,
                          const FormantVoiceConfig* voice, std::span<const PhonemeParams> overrides) {
    if (visemes) visemes->clear();
    if (plan.sample_rate != 16000 || !plan.total_samples || plan.total_samples > output.size() ||
        phrase.phones.size() != plan.phones.size() || phrase.phones.empty() ||
        phrase.phones.size() > kMaxRhythmPhones || !valid(params) ||
        (!overrides.empty() && (overrides.size() != phrase.phones.size() ||
                               !std::ranges::all_of(overrides, valid)))) return {};
    RenderResult result;
    if (vocoder == Vocoder::formant) {
        FormantVocoder synth(16000);
        if (voice) synth.setVoiceConfig(*voice);
        result = render_plan(synth, 1, phrase, plan, params, output, yield, yield_context, visemes, overrides);
    } else if (vocoder == Vocoder::psola) {
        PSOLAVocoder synth(ArpabetWAVDictionary);
        result = render_plan(synth, 2, phrase, plan, params, output, yield, yield_context, visemes, overrides);
    }
    if (!result.ok && visemes) visemes->clear();
    return result;
}

}  // namespace voice_experiment

voice_experiment::StreamResult voice_experiment::stream_tools(
    Vocoder vocoder, std::string_view text, ControlReader controls, PcmWriter writer, void* context) {
    if (!controls || !writer) return {};
    if (vocoder == Vocoder::formant) {
        StreamSink sink(writer, context, 1);
        FormantVocoder synth(16000);
        return stream(synth, sink, text, controls, context);
    }
    if (vocoder == Vocoder::psola) {
        StreamSink sink(writer, context, 2);
        PSOLAVocoder synth(ArpabetWAVDictionary);
        return stream(synth, sink, text, controls, context);
    }
    // PhonemeVocoder needs the full sequence to preserve its transitions.
    return {};
}
