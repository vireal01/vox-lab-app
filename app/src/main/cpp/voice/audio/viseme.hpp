#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace voice_experiment {

enum class Viseme : std::uint8_t { closed, wide_open, spread, rounded, teeth };

// ARPAbet phone to deliberately stylized mouth pose. Stress digits are ignored.
constexpr Viseme viseme_for(std::string_view phone)
{
    while (!phone.empty() && phone.back() >= '0' && phone.back() <= '2') phone.remove_suffix(1);
    if (phone == "M" || phone == "B" || phone == "P" || phone == "SIL" || phone == "SP" || phone == "PAU" || phone.empty()) return Viseme::closed;
    if (phone == "AA" || phone == "AE" || phone == "AH" || phone == "AW" || phone == "AY") return Viseme::wide_open;
    if (phone == "AO" || phone == "OW" || phone == "OY" || phone == "UH" || phone == "UW" || phone == "W") return Viseme::rounded;
    if (phone == "F" || phone == "V") return Viseme::teeth;
    constexpr std::string_view spread[] = {"EH","ER","EY","IH","IY","CH","DH","D","G","HH","JH","K","L","N","NG","R","S","SH","T","TH","Y","Z","ZH"};
    for (auto item : spread) if (phone == item) return Viseme::spread;
    return Viseme::closed;
}

inline constexpr std::size_t kMaxVisemeEvents = 256;

struct VisemeTimeline {
    std::uint32_t sample_offsets[kMaxVisemeEvents]{};
    Viseme mouths[kMaxVisemeEvents]{};
    std::uint16_t size = 0;
    void clear() { size = 0; }

    bool append(std::uint32_t offset, Viseme mouth)
    {
        if (size && mouths[size - 1] == mouth) return true;
        if (size == kMaxVisemeEvents || (size && offset < sample_offsets[size - 1])) return false;
        sample_offsets[size] = offset;
        mouths[size++] = mouth;
        return true;
    }
    Viseme at(std::uint32_t offset) const
    {
        Viseme result = Viseme::closed;
        for (std::size_t i = 0; i < size && sample_offsets[i] <= offset; ++i) result = mouths[i];
        return result;
    }
};

} // namespace voice_experiment
