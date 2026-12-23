#pragma once

#include "experiment_tools.hpp"

namespace voice_experiment {

struct DiphoneControls {
    bool crossfade = true;
    float crossfade_ms = 4;
    float fadeout_ms = 8;
    float unit_pitch_hz = 0;
    float speed = 1;
    std::uint16_t unit_duration_ms = 0;
    float volume = 1;
};

constexpr DiphoneControls diphone_panel_controls(int left, int center, int right)
{
    return {.unit_pitch_hz = left == 50 ? 0.0F : 55.0F + 1.1F * left,
            .speed = center < 50 ? 0.5F + 0.01F * center : 1.0F + 0.02F * (center - 50),
            .volume = right / 100.0F};
}

RenderResult render_diphone(std::string_view text, DiphoneControls controls,
                            std::span<std::int16_t> output, RenderYield yield = nullptr);

}  // namespace voice_experiment
