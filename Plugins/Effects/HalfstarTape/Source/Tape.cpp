// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Tape — VST3 plugin built with the Halfstar Plugin Kit.
// Sound: ToTape6 by Airwindows (Chris Johnson), MIT license, see Plugins/SDK/ThirdParty/airwindows.
#include "ToTape6/ToTape6.cpp"
#include "ToTape6/ToTape6Proc.cpp"

#include "halfstar/kit/Airwindows.h"
#include "halfstar/kit/Vst3Plugin.h"

namespace halfstar::plugins {

static const kit::ParamTable& table() {
    using namespace kit;
    static const ParamTable t = {
        P("Drive", -12, 12, 0, Kind::Linear, "dB", "Tape"),
        P("Soften", 0, 1, 0.5f, Kind::Linear, "%", "Tape"),
        P("Head bump", 0, 1, 0.5f, Kind::Linear, "%", "Tape"),
        P("Flutter", 0, 1, 0.35f, Kind::Linear, "%", "Tape"),
        P("Output", -12, 12, 0, Kind::Linear, "dB", "Output"),
        P("Mix", 0, 1, 1, Kind::Linear, "%", "Output"),
    };
    return t;
}

// Our parameters to the effect's own 0..1 values
static void map(const float* p, float* v) {
    v[0] = 0.5f + p[0] / 24.f;
    v[1] = p[1];
    v[2] = p[2];
    v[3] = p[3];
    v[4] = 0.5f + p[4] / 24.f;
    v[5] = p[5];
}

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar Tape", "Fx|Distortion", { 0xFADEAC33, 0x57301EC8, 0x33D8DDE1, 0x9D65A0F6 }, false, false, "",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::plugins::table(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::kit::AirwindowsProcessor<ToTape6, 6>(halfstar::plugins::map)); } } })
