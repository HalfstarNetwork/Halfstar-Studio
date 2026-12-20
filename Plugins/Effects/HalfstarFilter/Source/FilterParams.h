// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#pragma once
// Halfstar Filter — parameters (shared by the plugin and Halfstar Studio's editor)
#include "halfstar/kit/ParamSpec.h"

namespace halfstar {
namespace FiltP { enum { Type, Freq, Resonance, Mix, Count }; }

namespace params {
inline const kit::ParamTable& filter() {
    using namespace kit;
    static const ParamTable t = {
        C("Type", { "Low-pass", "High-pass", "Band-pass" }, 0),
        P("Frequency", 20, 20000, 20000, Kind::Log, "Hz"),
        P("Resonance", 0, 1, 0.2f, Kind::Linear, "%"),
        P("Mix", 0, 1, 1, Kind::Linear, "%"),
    };
    return t;
}
} // namespace params
} // namespace halfstar
