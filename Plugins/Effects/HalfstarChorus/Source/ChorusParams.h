// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#pragma once
// Halfstar Chorus — parameters (shared by the plugin and Halfstar Studio's editor)
#include "halfstar/kit/ParamSpec.h"

namespace halfstar {
namespace ChoP { enum { Rate, Depth, Mix, Count }; }

namespace params {
inline const kit::ParamTable& chorus() {
    using namespace kit;
    static const ParamTable t = {
        P("Rate", 0.05f, 5, 0.6f, Kind::Log, "Hz"),
        P("Depth", 0, 1, 0.5f, Kind::Linear, "%"),
        P("Mix", 0, 1, 0.5f, Kind::Linear, "%"),
    };
    return t;
}
} // namespace params
} // namespace halfstar
