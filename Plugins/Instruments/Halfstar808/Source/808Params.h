// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#pragma once
// Halfstar 808 — parameters (shared by the plugin and Halfstar Studio's editor)
#include "halfstar/kit/ParamSpec.h"

namespace halfstar {
namespace B808P { enum { Tune, Decay, Sustain, Release, Punch, PunchTime, Glide, GlideMode, Drive, Tone,
                         Click, Cutoff, Count }; }

namespace params {
inline const kit::ParamTable& bass808() {
    using namespace kit;
    static const ParamTable t = {
        P("Tune", -12, 12, 0, Kind::Int, "st", "Sound"),
        P("Decay", 0.05f, 6.f, 1.6f, Kind::Log, "s", "Envelope"),
        P("Sustain", 0, 1, 0, Kind::Linear, "%", "Envelope"),
        P("Release", 0.005f, 1.f, 0.06f, Kind::Log, "s", "Envelope"),
        P("Punch", 0, 24, 9, Kind::Linear, "st", "Attack"),
        P("Punch time", 0.005f, 0.3f, 0.045f, Kind::Log, "s", "Attack"),
        P("Glide", 0.005f, 0.6f, 0.09f, Kind::Log, "s", "Glide"),
        C("Glide mode", { "Slide notes", "Always (legato)", "Never" }, 0, "Glide"),
        P("Drive", 0, 1, 0.3f, Kind::Linear, "%", "Color"),
        P("Tone", 0, 1, 0.25f, Kind::Linear, "%", "Color"),
        P("Click", 0, 1, 0.25f, Kind::Linear, "%", "Attack"),
        P("Cutoff", 100, 20000, 9000, Kind::Log, "Hz", "Color"),
    };
    return t;
}
} // namespace params
} // namespace halfstar
