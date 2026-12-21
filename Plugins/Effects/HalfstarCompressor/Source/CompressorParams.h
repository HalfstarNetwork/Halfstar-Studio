// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#pragma once
// Halfstar Compressor — parameters (shared by the plugin and Halfstar Studio's editor)
#include "halfstar/kit/ParamSpec.h"

namespace halfstar {
namespace CompP { enum { Threshold, Ratio, Attack, Release, Makeup, Sidechain, Mix, Count }; }

namespace params {
inline const kit::ParamTable& compressor() {
    using namespace kit;
    static const ParamTable t = {
        P("Threshold", -60, 0, -18, Kind::Linear, "dB"),
        P("Ratio", 1, 20, 4, Kind::Log, ":1"),
        P("Attack", 0.1f, 100, 8, Kind::Log, "ms"),
        P("Release", 10, 1000, 120, Kind::Log, "ms"),
        P("Makeup", 0, 24, 0, Kind::Linear, "dB"),
        P("Sidechain (track)", 0, 128, 0, Kind::Int, "track"),
        P("Mix", 0, 1, 1, Kind::Linear, "%"),
    };
    return t;
}
} // namespace params
} // namespace halfstar
