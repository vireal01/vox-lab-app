#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace voice_experiment {

enum class PlanStatus { ok, invalid_config, unsupported_engine, unsupported_word, no_fit, capacity_exceeded };
enum class Stress : std::uint8_t { unknown, unstressed, primary, secondary };
inline constexpr std::size_t kMaxRhythmPhones = 128;

struct AnalyzedPhone {
    std::array<char, 3> symbol{};
    Stress stress = Stress::unknown;
    std::string_view name() const { return symbol.data(); }
};

struct PhoneGroup {
    std::uint16_t begin = 0;
    std::uint16_t end = 0;
    Stress stress = Stress::unknown;
    bool punctuation_after = false;
};

struct AnalyzedPhrase {
    std::vector<AnalyzedPhone> phones;
    std::vector<PhoneGroup> words;
    std::vector<PhoneGroup> syllables;
};

inline bool vowel_phone(std::string_view phone) {
    constexpr std::string_view vowels[] = {
        "AA", "AE", "AH", "AO", "AW", "AY", "EH", "ER", "EY",
        "IH", "IY", "OW", "OY", "UH", "UW"
    };
    for (auto vowel : vowels) if (phone == vowel) return true;
    return false;
}
std::vector<std::string> natural_phonemes(std::string_view text);
PlanStatus analyze_phrase(std::string_view text, AnalyzedPhrase& phrase);

}  // namespace voice_experiment
