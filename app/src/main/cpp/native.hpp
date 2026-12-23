#pragma once

#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

std::string render_voice(const std::string& engine, const std::string& mode,
                         const std::string& resources, const std::string& text,
                         const std::vector<std::string>& controls);

std::string analyze_voice(const std::string& text, bool rhythm);

namespace voice_lab {
constexpr int rate = 16000;

inline double effect_control(const char* arg, double low, double high) {
    std::size_t used = 0;
    const double value = std::stod(arg, &used);
    if (arg[used] || !(value >= low && value <= high))
        throw std::runtime_error("Invalid effect control.");
    return value;
}

bool apply_daisy_effect(std::vector<float>& audio, std::string_view command, int count, char** args);
}
