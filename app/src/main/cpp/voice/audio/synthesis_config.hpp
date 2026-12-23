#pragma once

namespace speech {

struct SynthesisConfig {
    // All values are percentages of the plain-text engine defaults.
    int pitch_percent = 100;
    int rate_percent = 100;
    int gain_percent = 100;

    constexpr bool valid() const
    {
        return pitch_percent >= 50 && pitch_percent <= 200 &&
               rate_percent >= 20 && rate_percent <= 500 &&
               gain_percent >= 0 && gain_percent <= 1000 && gain_percent % 2 == 0;
    }
};

}  // namespace speech
