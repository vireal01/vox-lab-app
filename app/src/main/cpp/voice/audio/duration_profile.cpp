#include "duration_profile.hpp"
#include "phoneme_sequence.hpp"

namespace voice_experiment {

PhoneDuration DurationProfile::for_phone(std::string_view name) const {
    if (vowel_phone(name)) return vowel;
    if (name == "M" || name == "N" || name == "NG" || name == "L" ||
        name == "R" || name == "W" || name == "Y") return sonorant;
    if (name == "F" || name == "V" || name == "TH" || name == "DH" ||
        name == "S" || name == "Z" || name == "SH" || name == "ZH" ||
        name == "HH") return fricative;
    return stop;
}

DurationProfile duration_profile(DurationEngine engine) {
    // Separate starting profiles. Bounds are engineering estimates; hardware
    // listening tests are needed to establish usable stretch ranges.
    constexpr DurationProfile formant{{110, 55, 500, 100}, {70, 35, 180, 35},
                                      {65, 30, 160, 20}, {55, 25, 110, 10}};
    constexpr DurationProfile psola{{110, 55, 500, 100}, {70, 35, 180, 35},
                                    {65, 30, 160, 20}, {55, 25, 110, 10}};
    if (engine == DurationEngine::formant) return formant;
    if (engine == DurationEngine::psola) return psola;
    return {};
}

}  // namespace voice_experiment
