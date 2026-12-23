#pragma once

#include <cstdint>
#include <string_view>

namespace voice_experiment {

enum class DurationEngine { formant, psola };

struct PhoneDuration {
    std::uint16_t baseline_ms;
    std::uint16_t min_ms;
    std::uint16_t max_ms;
    std::uint8_t stretch_weight;
};

struct DurationProfile {
    PhoneDuration vowel;
    PhoneDuration sonorant;
    PhoneDuration fricative;
    PhoneDuration stop;
    PhoneDuration for_phone(std::string_view name) const;
};

DurationProfile duration_profile(DurationEngine engine);

}  // namespace voice_experiment
