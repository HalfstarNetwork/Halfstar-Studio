// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Space — VST3 plugin built with the Halfstar Plugin Kit.
// Sound: Galactic by Airwindows (Chris Johnson), MIT license, see Plugins/SDK/ThirdParty/airwindows.
#include "Galactic/Galactic.cpp"
#include "Galactic/GalacticProc.cpp"

#include "halfstar/kit/Airwindows.h"
#include "halfstar/kit/Vst3Plugin.h"

namespace halfstar::plugins {

static const kit::ParamTable& table() {
    using namespace kit;
    static const ParamTable t = {
        P("Size", 0, 1, 0.8f, Kind::Linear, "%", "Space"),
        P("Freeze", 0, 1, 0.5f, Kind::Linear, "%", "Space"),
        P("Brightness", 0, 1, 0.5f, Kind::Linear, "%", "Space"),
        P("Detune", 0, 1, 0.3f, Kind::Linear, "%", "Space"),
        P("Mix", 0, 1, 0.35f, Kind::Linear, "%", "Output"),
    };
    return t;
}

// Our parameters to the effect's own 0..1 values
static void map(const float* p, float* v) {
    v[0] = 1.f - p[1]; // "Replace": how fast new sound takes over the tail
    v[1] = p[2];
    v[2] = p[3];
    v[3] = p[0];
    v[4] = p[4];
}

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar Space", "Fx|Reverb", { 0xA88AEE9C, 0x88429774, 0xDA889C5D, 0x1EF30305 }, false, false, "",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::plugins::table(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::kit::AirwindowsProcessor<Galactic, 5>(halfstar::plugins::map)); } } })
