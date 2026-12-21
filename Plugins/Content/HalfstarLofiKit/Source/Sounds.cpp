// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#include "halfstar/soundgen/Voices.h"

namespace halfstar::soundgen {

std::vector<Sound> sounds() {
    return {
        { "Kick.wav", [] { return lofi(kick({ 48, 120, 25, 7.f, 0.2f, 1.6f, 0.5 }), 3000.f); } },
        { "Snare.wav", [] { return lofi(snare(190.f, 16.f, 0.9f, 0.4)); } },
        { "Rim.wav", [] { return lofi(rim()); } },
        { "Closed Hat.wav", [] { return lofi(hat(0.1, 60.f), 6500.f); } },
        { "Open Hat.wav", [] { return lofi(hat(0.4, 10.f), 6500.f); } },
        { "Shaker.wav", [] { return lofi(shaker(), 6000.f); } },
        { "Perc.wav", [] { return lofi(tonal(600, 380, 50, 20, 0.3)); } },
        { "Vinyl Crackle (loop).wav", vinyl },
    };
}

} // namespace halfstar::soundgen
