// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#pragma once
// Halfstar Limiter — parameters (shared by the plugin and Halfstar Studio's editor)
#include "halfstar/kit/ParamSpec.h"

namespace halfstar {
namespace LimP { enum { Gain, Ceiling, Release, Count }; }

namespace params {
inline const kit::ParamTable& limiter() {
    using namespace kit;
    static const ParamTable t = {
        P("Gain", 0, 24, 0, Kind::Linear, "dB"),
        P("Ceiling", -12, 0, -0.3f, Kind::Linear, "dB"),
        P("Release", 1, 500, 60, Kind::Log, "ms"),
    };
    return t;
}
} // namespace params
} // namespace halfstar
