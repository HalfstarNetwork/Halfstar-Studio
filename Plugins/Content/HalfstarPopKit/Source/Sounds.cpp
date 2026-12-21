// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#include "halfstar/soundgen/Voices.h"

namespace halfstar::soundgen {

std::vector<Sound> sounds() {
    return {
        { "Kick.wav", [] { return kick({ 52, 150, 32, 8.f, 0.4f, 1.3f, 0.45 }); } },
        { "Snare.wav", [] { return snare(200.f, 11.f, 1.1f, 0.5); } },
        { "Clap.wav", [] { return clap(1500.f, 14.f); } },
        { "Snap.wav", snap },
        { "Closed Hat.wav", [] { return hat(0.1, 60.f, 7500.f); } },
        { "Open Hat.wav", [] { return hat(0.5, 8.f, 7500.f); } },
        { "Tambourine.wav", tambourine },
        { "Shaker.wav", [] { return shaker(); } },
        { "Crash.wav", [] { return crash(1.8f, 2.4); } },
        { "Sub Bass (C).wav", [] { return bass808(1.2f, 1.0f); } },
    };
}

} // namespace halfstar::soundgen
