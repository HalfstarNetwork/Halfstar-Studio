// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#pragma once
// Halfstar Delay — parameters (shared by the plugin and Halfstar Studio's editor)
#include "halfstar/kit/ParamSpec.h"

namespace halfstar {
namespace DelP { enum { Time, Feedback, PingPong, Tone, Mix, Count }; }

namespace params {
inline const kit::ParamTable& delay() {
    using namespace kit;
    static const ParamTable t = {
        C("Time", { "1/4", "1/8", "1/8 dotted", "1/16", "1/4 triplet", "1/8 triplet", "1/2" }, 2),
        P("Feedback", 0, 0.95f, 0.35f, Kind::Linear, "%"),
        B("Ping-pong", true),
        P("Tone", 500, 20000, 6000, Kind::Log, "Hz"),
        P("Mix", 0, 1, 0.25f, Kind::Linear, "%"),
    };
    return t;
}
} // namespace params
} // namespace halfstar
