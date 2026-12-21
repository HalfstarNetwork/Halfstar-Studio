// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#include "halfstar/soundgen/Voices.h"

namespace halfstar::soundgen {

std::vector<Sound> sounds() {
    return {
        { "Drone (C).wav", [] { return drone(48, 8.0, 0.4f); } },
        { "Dark Drone (A).wav", [] { return drone(45, 8.0, 0.15f); } },
        { "Pad (C).wav", [] { return drone(60, 5.0, 0.8f); } },
        { "Air.wav", [] { return air(8.0); } },
        { "Rain (loop).wav", rain },
        { "Riser.wav", [] { return riser(); } },
        { "Impact.wav", impact },
        { "Bell (C).wav", [] { return bell(72); } },
    };
}

} // namespace halfstar::soundgen
