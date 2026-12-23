#include "native.hpp"

#include <cstddef>
#include <memory>
#include <new>
#include <stdexcept>

#include "Effects/autowah.h"
#include "Effects/chorus.h"
#include "Effects/decimator.h"
#include "Effects/flanger.h"
#include "Effects/overdrive.h"
#include "Effects/phaser.h"
#include "Effects/pitchshifter.h"
#include "Effects/reverbsc.h"

namespace voice_lab {
namespace {
template <typename Effect>
struct FreshEffect {
    alignas(Effect) std::byte bytes[sizeof(Effect)]{};
    Effect* effect = ::new (static_cast<void*>(bytes)) Effect;
    ~FreshEffect() { std::destroy_at(effect); }
};

template <typename Effect>
void process(std::vector<float>& audio, Effect& effect) {
    for (auto& sample : audio) sample = effect.Process(sample);
}
}

bool apply_daisy_effect(std::vector<float>& audio, std::string_view command, int count, char** args) {
    const auto value = [&](int index, double low, double high) {
        return effect_control(args[index], low, high);
    };
    const auto percent = [&](int index, float high = 100) {
        return value(index, 0, high) / 100;
    };
    // Each stage starts with fresh, zero-initialized delay and oscillator state.
    if (command == "daisy_autowah" && count == 2) {
        auto storage = std::make_unique<FreshEffect<daisysp::Autowah>>();
        auto& effect = *storage->effect;
        effect.Init(rate);
        effect.SetWah(percent(0));
        effect.SetLevel(value(1, 0.1, 4));
        effect.SetDryWet(100);
        process(audio, effect);
    } else if (command == "daisy_chorus" && count == 4) {
        auto storage = std::make_unique<FreshEffect<daisysp::ChorusEngine>>();
        auto& effect = *storage->effect;
        effect.Init(rate);
        effect.SetDelayMs(value(0, 1, 35));
        effect.SetLfoFreq(value(1, 0.05, 8));
        effect.SetLfoDepth(percent(2, 90));
        effect.SetFeedback(percent(3, 80));
        process(audio, effect);
    } else if (command == "daisy_decimator" && count == 2) {
        daisysp::Decimator effect;
        effect.Init();
        effect.SetDownsampleFactor(percent(0));
        effect.SetBitsToCrush(16 - static_cast<int>(value(1, 2, 16)));
        process(audio, effect);
    } else if (command == "daisy_flanger" && count == 4) {
        auto storage = std::make_unique<FreshEffect<daisysp::Flanger>>();
        auto& effect = *storage->effect;
        effect.Init(rate);
        effect.SetDelayMs(value(0, 0.1, 7));
        effect.SetLfoFreq(value(1, 0.05, 8));
        effect.SetLfoDepth(percent(2, 90));
        effect.SetFeedback(percent(3, 95));
        process(audio, effect);
    } else if (command == "daisy_overdrive" && count == 1) {
        daisysp::Overdrive effect;
        effect.Init();
        effect.SetDrive(percent(0));
        process(audio, effect);
    } else if (command == "daisy_pitch_shift" && count == 3) {
        const auto semitones = value(0, -24, 24);
        const auto window = value(1, 20, 120);
        const auto flutter = percent(2);
        if (semitones == 0 && flutter == 0) return true;
        auto storage = std::make_unique<FreshEffect<daisysp::PitchShifter>>();
        auto& effect = *storage->effect;
        effect.Init(rate);
        effect.SetDelSize(static_cast<unsigned>(window * (rate / 1000)));
        effect.SetTransposition(semitones);
        effect.SetFun(flutter);
        process(audio, effect);
    } else if (command == "daisy_phaser" && count == 4) {
        auto storage = std::make_unique<FreshEffect<daisysp::PhaserEngine>>();
        auto& effect = *storage->effect;
        effect.Init(rate);
        effect.SetFreq(value(0, 100, 4000));
        effect.SetLfoFreq(value(1, 0.05, 8));
        effect.SetLfoDepth(percent(2, 90));
        effect.SetFeedback(percent(3, 75));
        process(audio, effect);
    } else if (command == "daisy_reverb" && count == 2) {
        auto storage = std::make_unique<FreshEffect<daisysp::ReverbSc>>();
        auto& effect = *storage->effect;
        if (effect.Init(rate)) throw std::runtime_error("DaisySP reverb initialization failed.");
        effect.SetFeedback(percent(0, 98));
        effect.SetLpFreq(value(1, 200, 7000));
        for (auto& sample : audio) {
            float left = 0, right = 0;
            effect.Process(sample, sample, &left, &right);
            sample = (left + right) * 0.5f;
        }
    } else {
        return false;
    }
    return true;
}
}
