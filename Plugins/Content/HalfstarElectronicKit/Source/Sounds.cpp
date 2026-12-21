// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#include "halfstar/soundgen/Voices.h"

namespace halfstar::soundgen {

std::vector<Sound> sounds() {
    return {
        { "Kick.wav", [] { return kick({ 50, 160, 45, 9.f, 0.35f, 1.4f, 0.5 }); } },
        { "Kick Long.wav", [] { return kick({ 44, 140, 30, 3.5f, 0.25f, 1.6f, 1.0 }); } },
        { "Clap.wav", [] { return clap(1100.f, 9.f, 0.7); } },
        { "Snare.wav", [] { return snare(210.f, 18.f, 0.5f, 0.35); } },
        { "Closed Hat.wav", [] { return hat(0.08, 80.f, 9000.f, 0.25f); } },
        { "Open Hat.wav", [] { return hat(0.45, 9.f, 8500.f, 0.25f); } },
        { "Ride.wav", ride },
        { "Shaker.wav", [] { return shaker(0.12, 7500.f); } },
        { "Rimshot.wav", [] { return rim(2100.f, 680.f); } },
        { "Tom.wav", [] { return tonal(220, 120, 18, 9, 0.6); } },
        { "Crash.wav", [] { return crash(1.6f, 2.4); } },
    };
}

} // namespace halfstar::soundgen
