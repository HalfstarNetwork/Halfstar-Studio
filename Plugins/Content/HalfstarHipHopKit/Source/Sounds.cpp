// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#include "halfstar/soundgen/Voices.h"

namespace halfstar::soundgen {

std::vector<Sound> sounds() {
    return {
        { "Kick.wav", [] { return kick({}); } },
        { "Kick Hard.wav", [] { return kick({ 50, 220, 35, 7.f, 0.8f, 3.f, 0.5 }); } },
        { "Snare.wav", [] { return snare(); } },
        { "Clap.wav", [] { return clap(); } },
        { "Closed Hat.wav", [] { return hat(0.12, 55.f); } },
        { "Open Hat.wav", [] { return hat(0.6, 7.f); } },
        { "Rim.wav", [] { return rim(); } },
        { "Perc.wav", [] { return tonal(720, 420, 60, 18, 0.3); } },
        { "Snap.wav", snap },
        { "Crash.wav", [] { return crash(); } },
        { "808 (C).wav", [] { return bass808(); } },
        { "808 Distorted (C).wav", [] { return bass808(5.f, 1.2f); } },
    };
}

} // namespace halfstar::soundgen
