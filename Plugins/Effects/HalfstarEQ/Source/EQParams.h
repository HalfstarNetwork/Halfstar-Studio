// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#pragma once
// Halfstar EQ — parameters (shared by the plugin and Halfstar Studio's editor)
#include "halfstar/kit/ParamSpec.h"

namespace halfstar {
namespace EqP { enum { LowCut, LowGain, LowFreq, MidGain, MidFreq, MidQ, HighGain, HighFreq, HighCut, Count }; }

namespace params {
inline const kit::ParamTable& eq() {
    using namespace kit;
    static const ParamTable t = {
        P("Low cut", 20, 1000, 20, Kind::Log, "Hz"),
        P("Low", -18, 18, 0, Kind::Linear, "dB"),
        P("Low freq", 40, 500, 110, Kind::Log, "Hz"),
        P("Mid", -18, 18, 0, Kind::Linear, "dB"),
        P("Mid freq", 150, 8000, 1000, Kind::Log, "Hz"),
        P("Mid Q", 0.3f, 6, 1, Kind::Log),
        P("High", -18, 18, 0, Kind::Linear, "dB"),
        P("High freq", 2000, 16000, 8000, Kind::Log, "Hz"),
        P("High cut", 1000, 20000, 20000, Kind::Log, "Hz"),
    };
    return t;
}
} // namespace params
} // namespace halfstar
