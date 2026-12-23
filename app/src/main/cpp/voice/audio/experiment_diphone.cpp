#include "experiment_diphone.hpp"

#include "TinyTTSTools/SoundDictionary/AudioDictionary.h"
#include "TinyTTSTools/SoundDictionary/DiphoneWAVDictionary.h"
#include "TinyTTSTools/Vocoder/DiphoneVocoder.h"

voice_experiment::RenderResult voice_experiment::render_diphone(
    std::string_view text, DiphoneControls controls, std::span<std::int16_t> output,
    RenderYield yield)
{
    AudioDictionary bank(DIPHONES, NUM_DIPHONES, 8000, PhonemeType::ARPAbet, 1, 16);
    DiphoneVocoder synth(bank);
    synth.setCrossFade(controls.crossfade);
    synth.setCrossFadeDuration(controls.crossfade_ms);
    synth.setFadeOutDuration(controls.fadeout_ms);
#ifndef ESP_PLATFORM
#endif
    return render_concatenated(synth, synth.sampleRate(), text,
        {.pitch_hz = controls.unit_pitch_hz, .speed = controls.speed,
         .duration_ms = controls.unit_duration_ms, .volume = controls.volume}, output, yield);
}
