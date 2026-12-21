// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Console — VST3 plugin built with the Halfstar Plugin Kit.
// Sound: Mackity by Airwindows (Chris Johnson), MIT license, see Plugins/SDK/ThirdParty/airwindows.
#include "Mackity/Mackity.cpp"
#include "Mackity/MackityProc.cpp"

#include "halfstar/kit/Airwindows.h"
#include "halfstar/kit/Vst3Plugin.h"

namespace halfstar::plugins {

static const kit::ParamTable& table() {
    using namespace kit;
    static const ParamTable t = {
        P("Drive", 0, 1, 0.3f, Kind::Linear, "%", "Console"),
        P("Output", 0, 1, 0.7f, Kind::Linear, "%", "Console"),
    };
    return t;
}

// Our parameters to the effect's own 0..1 values
static void map(const float* p, float* v) {
    v[0] = p[0];
    v[1] = p[1];
}

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar Console", "Fx|Distortion", { 0x06BB3B41, 0x57506F90, 0x4544C9D7, 0x3CFFCC3C }, false, false, "",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::plugins::table(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::kit::AirwindowsProcessor<Mackity, 2>(halfstar::plugins::map)); } } })
