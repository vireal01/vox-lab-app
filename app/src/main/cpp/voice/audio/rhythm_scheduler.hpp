#pragma once

#include "duration_profile.hpp"
#include "phoneme_sequence.hpp"

namespace voice_experiment {

enum class RhythmPattern : std::uint8_t { words, syllables, whole, sparse };

struct RhythmConfig {
    std::uint16_t bpm = 120;
    std::uint8_t beats = 4;
    std::uint8_t grid_ticks = 2;
    RhythmPattern pattern = RhythmPattern::syllables;
    std::uint32_t revision = 0;
    bool operator==(const RhythmConfig&) const = default;
};

struct PlannedPhone {
    std::uint32_t start_sample;
    std::uint32_t end_sample;
    std::uint16_t duration_ms;
};

// An empty phone range is an explicit rest. Event boundaries cover the plan.
struct PlannedEvent {
    std::uint32_t start_sample;
    std::uint32_t end_sample;
    std::uint16_t begin_phone;
    std::uint16_t end_phone;
};

struct SpeechPlan {
    RhythmConfig config;
    std::uint32_t sample_rate = 0;
    std::uint32_t total_samples = 0;
    std::vector<PlannedPhone> phones;
    std::vector<PlannedEvent> events;
};

PlanStatus schedule(const AnalyzedPhrase& phrase, const RhythmConfig& config,
                    const DurationProfile& profile, std::uint32_t sample_rate,
                    std::uint32_t max_samples, SpeechPlan& plan);

}  // namespace voice_experiment
