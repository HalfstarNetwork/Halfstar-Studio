// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#pragma once
// Halfstar Reverb — parameters (shared by the plugin and Halfstar Studio's editor)
#include "halfstar/kit/ParamSpec.h"

namespace halfstar {
namespace RevP { enum { Size, Damping, Width, PreDelay, LowCut, Mix, Count }; }

namespace params {
inline const kit::ParamTable& reverb() {
    using namespace kit;
    static const ParamTable t = {
        P("Size", 0, 1, 0.6f, Kind::Linear, "%"),
        P("Damping", 0, 1, 0.45f, Kind::Linear, "%"),
        P("Width", 0, 1, 1, Kind::Linear, "%"),
        P("Pre-delay", 0, 120, 10, Kind::Linear, "ms"),
        P("Low cut", 20, 1000, 200, Kind::Log, "Hz"),
        P("Mix", 0, 1, 0.25f, Kind::Linear, "%"),
    };
    return t;
}
} // namespace params
} // namespace halfstar
