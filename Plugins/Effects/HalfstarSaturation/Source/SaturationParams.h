// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#pragma once
// Halfstar Saturation — parameters (shared by the plugin and Halfstar Studio's editor)
#include "halfstar/kit/ParamSpec.h"

namespace halfstar {
namespace SatP { enum { Drive, Type, Tone, Output, Mix, Count }; }

namespace params {
inline const kit::ParamTable& saturation() {
    using namespace kit;
    static const ParamTable t = {
        P("Drive", 0, 1, 0.3f, Kind::Linear, "%"),
        C("Type", { "Soft", "Hard", "Tube", "Bitcrush" }, 0),
        P("Tone", 500, 20000, 16000, Kind::Log, "Hz"),
        P("Output", -18, 6, 0, Kind::Linear, "dB"),
        P("Mix", 0, 1, 1, Kind::Linear, "%"),
    };
    return t;
}
} // namespace params
} // namespace halfstar
