// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Crusher — VST3 plugin built with the Halfstar Plugin Kit.
// Sound: DeRez2 by Airwindows (Chris Johnson), MIT license, see Plugins/SDK/ThirdParty/airwindows.
#include "DeRez2/DeRez2.cpp"
#include "DeRez2/DeRez2Proc.cpp"

#include "halfstar/kit/Airwindows.h"
#include "halfstar/kit/Vst3Plugin.h"

namespace halfstar::plugins {

static const kit::ParamTable& table() {
    using namespace kit;
    static const ParamTable t = {
        P("Rate", 0, 1, 0.6f, Kind::Linear, "%", "Crush"),
        P("Bits", 0, 1, 0.7f, Kind::Linear, "%", "Crush"),
        P("Hard", 0, 1, 0.5f, Kind::Linear, "%", "Crush"),
        P("Mix", 0, 1, 1, Kind::Linear, "%", "Output"),
    };
    return t;
}

// Our parameters to the effect's own 0..1 values
static void map(const float* p, float* v) {
    for (int i = 0; i < 4; ++i) v[i] = p[i];
}

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar Crusher", "Fx|Distortion", { 0xC9909CF7, 0x6144EEF5, 0x5E02AD31, 0xCBA1E64B }, false, false, "",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::plugins::table(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::kit::AirwindowsProcessor<DeRez2, 4>(halfstar::plugins::map, true)); } } })
