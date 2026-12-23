#pragma once

#include <algorithm>
#include <array>
#include <string_view>

#include "TinyTTSTools/Vocoder/FormantVoiceConfig.h"
#include "audio/experiment_diphone.hpp"

inline const std::array formant_presets{
    std::pair{"Adult Male", &FormantVoice::AdultMale},
    std::pair{"Adult Female", &FormantVoice::AdultFemale},
    std::pair{"Deep Male", &FormantVoice::DeepMale},
    std::pair{"Child", &FormantVoice::Child},
    std::pair{"Robotic", &FormantVoice::Robotic},
    std::pair{"Elf", &FormantVoice::Elf},
    std::pair{"Little Robot", &FormantVoice::LittleRobot},
    std::pair{"Stuffy Guy", &FormantVoice::StuffyGuy},
    std::pair{"Little Old Lady", &FormantVoice::LittleOldLady},
    std::pair{"Extra Terrestrial", &FormantVoice::ExtraTerrestrial},
};

template<class Field>
void formant_fields(FormantVoiceConfig& v, Field field) {
#define RANGE(group, key, min, max, step) field(group, #key, v.key, min, max, step)
#define SWITCH(group, key) field(group, #key, v.key, 0, 1, 1)
    RANGE("Vocal tract", mouthScale, 0.5, 1.8, 0.01);
    RANGE("Vocal tract", throatScale, 0.5, 1.8, 0.01);
    SWITCH("Vocal tract", enableF4);
    RANGE("Vocal tract", overlapMs, 0, 15, 0.1);
    RANGE("Excitation", breathiness, 0, 0.2, 0.001);
    RANGE("Excitation", spectralTilt, 0, 1, 0.01);
    RANGE("Excitation", jitterPct, 0, 0.05, 0.001);
    RANGE("Excitation", shimmerPct, 0, 0.05, 0.001);
    RANGE("Nasal", nasalLowpass, 0, 1, 0.01);
    SWITCH("Nasal", enableNasalNotch);
    RANGE("Nasal", nasalNotchFreq1, 400, 1800, 1);
    RANGE("Nasal", nasalNotchFreq2, 1500, 4000, 1);
    RANGE("Nasal", nasalNotchBw1, 40, 350, 1);
    RANGE("Nasal", nasalNotchBw2, 100, 650, 1);
    RANGE("Nasal", nasalNotchDepth, 0, 1, 0.01);
    SWITCH("Variation", enableFormantRandom);
    RANGE("Variation", formantRandomCents, 0, 60, 1);
    RANGE("Variation", bandwidthRandomPct, 0, 0.2, 0.01);
    RANGE("Voice prosody", baseF0, 50, 400, 1);
    RANGE("Voice prosody", speedScale, 0.5, 2, 0.01);
    RANGE("Voice prosody", pitchFallPerSec, 0, 40, 0.1);
    SWITCH("Voice prosody", enableStressPitch);
    RANGE("Voice prosody", stressPitchRisePrimary, 0, 50, 1);
    RANGE("Voice prosody", stressPitchRiseSecondary, 0, 50, 1);
    RANGE("Voice prosody", stressEnergyBoostPrimary, 1, 1.5, 0.01);
    RANGE("Voice prosody", stressEnergyBoostSecondary, 1, 1.5, 0.01);
    RANGE("Voice prosody", stressDecayPortion, 0, 1, 0.01);
    RANGE("Dynamics", targetRMS, 1000, 8000, 10);
    RANGE("Dynamics", fricativeTargetRMS, 1000, 6000, 10);
    RANGE("Dynamics", rmsAdaptRate, 0, 1, 0.01);
    RANGE("Fricatives", sibilantGain, 0, 1, 0.01);
    RANGE("Fricatives", postalveolarGain, 0, 1, 0.01);
    RANGE("Fricatives", fricativeMaxPeak, 1000, 16000, 10);
    RANGE("Fricatives", deEsserThreshold, 0, 1, 0.01);
    RANGE("Fricatives", deEsserAtten, 0, 1, 0.01);
    RANGE("Sibilants", sibilantHFFormantScale, 0.3, 1, 0.01);
    RANGE("Sibilants", sibilantDynamicTargetRMS, 1000, 6000, 10);
    RANGE("Sibilants", sibilantCompressionRatio, 1, 5, 0.01);
    RANGE("Sibilants", sibilantAttack, 0, 1, 0.01);
    RANGE("Sibilants", sibilantRelease, 0, 1, 0.01);
    RANGE("Sibilants", sibilantFinalGain, 0, 1, 0.01);
    RANGE("Sibilants", sibilantLowpassMix, 0, 1, 0.01);
#undef SWITCH
#undef RANGE
}

// IDs are the pinned PhonemeModifier values. PSOLA omits modifiers whose
// effects require a formant model or have no effect on recorded samples.
inline const std::array<std::string_view, 26> modifiers{
    "None", "Primary stress", "Secondary stress", "Long", "Half long",
    "Nasalized", "Palatalized", "Labialized", "Velarized", "Pharyngealized",
    "Aspirated", "Unreleased", "Devoiced", "Voiced", "Breathy", "Creaky",
    "Syllabic", "Rhoticized", "High tone", "Mid tone", "Low tone", "Rising tone",
    "Falling tone", "Dipping tone", "Peaking tone", "Checked tone",
};

inline bool supports_modifier(unsigned id, bool formant, bool rhythm) {
    constexpr std::array timing_only{1u, 2u, 3u, 4u, 10u, 16u};
    if (id >= modifiers.size() || id == 19 ||
        (rhythm && std::ranges::find(timing_only, id) != timing_only.end())) return false;
    return formant || id <= 4 || id == 10 || id == 12 || id == 13 ||
           id == 14 || id == 16 || id >= 18;
}

template<class Field>
void phone_fields(voice_experiment::PhonemeParams& p, Field field) {
    field("Phoneme", "pitch_hz", p.pitch_hz, 0, 400, 1);
    field("Phoneme", "speed", p.speed, 0.5, 2, 0.01);
    field("Phoneme", "duration_ms", p.duration_ms, 0, 300, 1);
    field("Phoneme", "volume", p.volume, 0, 1, 0.01);
    field("Phoneme", "voicing", p.voicing, 0, 1, 0.01);
    field("Phoneme", "f0_start_ratio", p.f0_start_ratio, 0.5, 2, 0.01);
    field("Phoneme", "f0_mid_ratio", p.f0_mid_ratio, 0.5, 2, 0.01);
    field("Phoneme", "f0_end_ratio", p.f0_end_ratio, 0.5, 2, 0.01);
    field("Phoneme", "modifier", p.modifier, 0, modifiers.size() - 1, 1);
}

using Concatenation = voice_experiment::DiphoneControls;

template<class Field>
void concat_fields(Concatenation& c, Field field) {
    field("Joins", "crossfade", c.crossfade, 0, 1, 1);
    field("Joins", "crossfade_ms", c.crossfade_ms, 0, 30, 0.125);
    field("Joins", "fadeout_ms", c.fadeout_ms, 0, 30, 0.125);
    field("Recorded units", "unit_pitch_hz", c.unit_pitch_hz, 0, 220, 1);
    field("Recorded units", "speed", c.speed, 0.5, 2, 0.01);
    field("Recorded units", "unit_duration_ms", c.unit_duration_ms, 0, 300, 1);
    field("Recorded units", "volume", c.volume, 0, 1, 0.01);
}

template<class Field>
void pico_fields(speech::SynthesisConfig& c, Field field) {
    field("Prosody", "pitch_percent", c.pitch_percent, 50, 200, 1);
    field("Prosody", "rate_percent", c.rate_percent, 20, 500, 1);
    field("Prosody", "gain_percent", c.gain_percent, 0, 1000, 2);
}

inline constexpr std::array rhythm_patterns{"words", "syllables", "whole", "sparse"};
inline constexpr std::array rhythm_beats{1, 2, 4, 8, 12, 16};
inline constexpr std::array rhythm_grid{1, 2, 4};

template<class Field>
void rhythm_fields(voice_experiment::RhythmConfig& c, Field field) {
    field("Rhythm", "bpm", c.bpm, 40, 240, 1);
    field("Rhythm", "beats", c.beats, 1, 16, 1);
    field("Rhythm", "grid_ticks", c.grid_ticks, 1, 4, 1);
    field("Rhythm", "pattern", c.pattern, 0, rhythm_patterns.size() - 1, 1);
}
