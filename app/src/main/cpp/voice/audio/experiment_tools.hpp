#pragma once

#include <cstdint>
#include <span>
#include <string_view>
#include <vector>
#include "viseme.hpp"
#include "rhythm_scheduler.hpp"

struct FormantVoiceConfig;
class ConcatenatedAudioVocoder;

namespace voice_experiment {

enum class Vocoder { formant, psola, phoneme };

struct PhonemeParams {
    float pitch_hz = 0;
    float speed = 1;
    std::uint16_t duration_ms = 0;
    float volume = 1;
    float voicing = 1;
    float f0_start_ratio = 1;
    float f0_mid_ratio = 1;
    float f0_end_ratio = 1;
    std::uint8_t modifier = 0;
};

struct RenderResult {
    bool ok = false;
    std::size_t samples = 0;
};

using RenderYield = void (*)(void* context);

// The result is mono PCM16 at 16 kHz. A duration override replaces speed for
// that phoneme. Empty overrides apply pitch_hz and speed to the whole phrase.
RenderResult render_tools(Vocoder vocoder, std::string_view text, float pitch_hz,
                          float speed, std::span<std::int16_t> output,
                          std::span<const PhonemeParams> overrides = {},
                          VisemeTimeline* visemes = nullptr,
                          const FormantVoiceConfig* voice = nullptr);

// Render the complete phrase with one fixed parameter snapshot. The optional
// yield callback runs after each PCM write so embedded callers can service
// FreeRTOS while the vocoder processes a phrase.
RenderResult render_tools(Vocoder vocoder, std::string_view text,
                          PhonemeParams params, std::span<std::int16_t> output,
                          RenderYield yield = nullptr, void* yield_context = nullptr,
                          VisemeTimeline* visemes = nullptr,
                          const FormantVoiceConfig* voice = nullptr);

// Execute a 16 kHz rhythm plan with one vocoder instance and measured viseme offsets.
RenderResult render_tools(Vocoder vocoder, const AnalyzedPhrase& phrase,
                          const SpeechPlan& plan, PhonemeParams params,
                          std::span<std::int16_t> output, RenderYield yield = nullptr,
                          void* yield_context = nullptr, VisemeTimeline* visemes = nullptr,
                          const FormantVoiceConfig* voice = nullptr,
                          std::span<const PhonemeParams> overrides = {});

// Whole-sequence rendering preserves the concatenative vocoder's lookahead.
RenderResult render_concatenated(ConcatenatedAudioVocoder& synth, unsigned sample_rate, std::string_view text,
                                 PhonemeParams params, std::span<std::int16_t> output,
                                 RenderYield yield = nullptr);

// Synchronous producer API. Call from a synthesis task, never an audio DMA
// callback. The sink may block for backpressure and returns false to cancel.
// Values are sampled once immediately before each phoneme is rendered.
using ControlReader = PhonemeParams (*)(void* context, std::size_t index, const char* phoneme);
using PcmWriter = bool (*)(void* context, std::span<const std::int16_t> pcm);
struct StreamResult {
    bool ok = false;
    bool cancelled = false;
    std::size_t phonemes = 0;
    std::size_t samples = 0;
};
StreamResult stream_tools(Vocoder vocoder, std::string_view text, ControlReader controls,
                          PcmWriter writer, void* context);

}  // namespace voice_experiment
