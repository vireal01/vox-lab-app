#pragma once

#include <bit>
#include <cstdint>

namespace wav {

struct Header {
    char riff[4] = {'R', 'I', 'F', 'F'};
    std::uint32_t riff_bytes;
    char wave[4] = {'W', 'A', 'V', 'E'};
    char fmt[4] = {'f', 'm', 't', ' '};
    std::uint32_t fmt_bytes = 16;
    std::uint16_t encoding = 1;
    std::uint16_t channels = 1;
    std::uint32_t sample_rate;
    std::uint32_t byte_rate;
    std::uint16_t frame_bytes = sizeof(std::int16_t);
    std::uint16_t sample_bits = 16;
    char data[4] = {'d', 'a', 't', 'a'};
    std::uint32_t data_bytes;
};

static_assert(sizeof(Header) == 44);
static_assert(std::endian::native == std::endian::little);

// pcm_bytes is the size of the bounded PCM16 buffer supplied by the caller.
constexpr Header make_header(std::uint32_t sample_rate_hz, std::uint32_t pcm_bytes)
{
    return Header{
        .riff_bytes = 36 + pcm_bytes,
        .sample_rate = sample_rate_hz,
        .byte_rate = 2 * sample_rate_hz,
        .data_bytes = pcm_bytes,
    };
}

}  // namespace wav
