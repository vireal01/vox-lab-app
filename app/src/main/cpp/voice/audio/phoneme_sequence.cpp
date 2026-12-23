#include "phoneme_sequence.hpp"

#include "TinyTTSTools/Basic/StringUtils.h"
#include "TinyTTSTools/Basic/Tokenizer.h"
#include "TinyTTSTools/G2P/G2PDictionaryAndRulesModel.h"

namespace voice_experiment {
namespace {

bool allowed_phone(std::string_view phone) {
    constexpr std::string_view consonants[] = {
        "B", "CH", "D", "DH", "F", "G", "HH", "JH", "K", "L", "M", "N",
        "NG", "P", "R", "S", "SH", "T", "TH", "V", "W", "Y", "Z", "ZH"
    };
    for (auto consonant : consonants) if (phone == consonant) return true;
    return vowel_phone(phone);
}

bool legal_onset(std::string_view first, std::string_view second) {
    if (first == "S") return second == "P" || second == "T" || second == "K" ||
                             second == "L" || second == "M" || second == "N" || second == "W";
    if (second == "R") return first == "P" || first == "B" || first == "T" ||
        first == "D" || first == "K" || first == "G" || first == "F" ||
        first == "TH" || first == "SH";
    if (second == "L") return first == "P" || first == "B" || first == "K" ||
        first == "G" || first == "F" || first == "S";
    return (second == "W" && (first == "T" || first == "D" || first == "K" ||
                              first == "G" || first == "TH"));
}

void syllabify(AnalyzedPhrase& phrase, PhoneGroup word) {
    auto begin = word.begin;
    auto previous = word.end;
    for (auto index = begin; index < word.end; ++index) {
        if (!vowel_phone(phrase.phones[index].name())) continue;
        if (previous != word.end) {
            auto split = index;
            if (split > previous + 1 && phrase.phones[split - 1].name() != "NG") {
                --split;
                if (split > previous + 1 &&
                    legal_onset(phrase.phones[split - 1].name(), phrase.phones[split].name())) {
                    --split;
                    const auto first = phrase.phones[split].name();
                    if (split > previous + 1 && phrase.phones[split - 1].name() == "S" &&
                        (first == "P" || first == "T" || first == "K")) --split;
                }
            }
            phrase.syllables.push_back({begin, split, phrase.phones[previous].stress});
            begin = split;
        }
        previous = index;
    }
    const auto stress = previous == word.end ? Stress::unknown : phrase.phones[previous].stress;
    phrase.syllables.push_back({begin, word.end, stress, word.punctuation_after});
}

}  // namespace

std::vector<std::string> natural_phonemes(std::string_view text) {
    G2PDictionaryAndRulesModel g2p;
    std::vector<std::string> phonemes;
    for (const auto& word : Tokenizer::tokenize(std::string(text))) {
        if (word == ".") {
            phonemes.emplace_back("SIL");
            continue;
        }
        const auto parts = StringUtils::split(g2p.wordToPhonemes(word), ' ');
        phonemes.insert(phonemes.end(), parts.begin(), parts.end());
        phonemes.emplace_back("SP");
    }
    return phonemes;
}

PlanStatus analyze_phrase(std::string_view text, AnalyzedPhrase& phrase) {
    phrase = {};
    if (text.size() > 511) return PlanStatus::capacity_exceeded;
    AnalyzedPhrase result;
    G2PDictionaryAndRulesModel g2p;
    for (const auto& word : Tokenizer::tokenize(std::string(text))) {
        if (word == ".") {
            if (!result.words.empty()) result.words.back().punctuation_after = true;
            continue;
        }
        const auto begin = static_cast<std::uint16_t>(result.phones.size());
        for (auto part : StringUtils::split(g2p.wordToPhonemes(word), ' ')) {
            Stress stress = Stress::unknown;
            if (!part.empty() && part.back() >= '0' && part.back() <= '2') {
                stress = static_cast<Stress>(part.back() - '0' + 1);
                part.pop_back();
            }
            if (part == "SP" || part == "SIL" || part == "PAU") continue;
            if (!allowed_phone(part)) return PlanStatus::unsupported_word;
            if (result.phones.size() == kMaxRhythmPhones) return PlanStatus::capacity_exceeded;
            AnalyzedPhone phone;
            part.copy(phone.symbol.data(), part.size());
            phone.stress = stress;
            result.phones.push_back(phone);
        }
        const auto end = static_cast<std::uint16_t>(result.phones.size());
        if (begin == end) return PlanStatus::unsupported_word;
        result.words.push_back({begin, end});
    }
    if (result.words.empty()) return PlanStatus::unsupported_word;
    for (const auto word : result.words) syllabify(result, word);
    phrase = std::move(result);
    return PlanStatus::ok;
}

}  // namespace voice_experiment
