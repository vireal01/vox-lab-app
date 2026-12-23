#pragma once

#include <filesystem>
#include <span>
#include <string_view>

#include "audio/synthesis_config.hpp"
#include "audio/experiment_tools.hpp"

voice_experiment::RenderResult render_pico(const std::filesystem::path& resources,
    std::string_view text, speech::SynthesisConfig config, std::span<std::int16_t> output);
