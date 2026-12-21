// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Stereo — VST3 plugin built with the Halfstar Plugin Kit.
#include "halfstar/kit/Dsp.h"
#include "halfstar/kit/Vst3Plugin.h"

namespace halfstar::plugins {

using namespace halfstar::dsp;

namespace StereoP { enum { Width, MonoBelow, Haas, Count }; }

static const kit::ParamTable& table() {
    using namespace kit;
    static const ParamTable t = {
        P("Width", 0, 2, 1.2f, Kind::Linear, "%", "Stereo"),
        P("Mono below", 20, 500, 120, Kind::Log, "Hz", "Stereo"),
        P("Spread", 0, 25, 0, Kind::Linear, "ms", "Stereo"),
    };
    return t;
}

class StereoEffect : public kit::Processor {
    float sr = 48000;
    Biquad side;
    DelayLine delay;
public:
    void prepare(float s) override { sr = s; delay.resize(int(sr * 0.03f) + 8); reset(); }
    void reset() override { side.reset(); delay.clear(); }
    void process(float* L, float* R, int n, const float* p, const kit::ProcessContext&, const kit::NoteEvent*, int) override {
        using namespace StereoP;
        side.set(Biquad::HighPass, sr, p[MonoBelow], 0.7071f);
        const float late = p[Haas] * 0.001f * sr;
        for (int i = 0; i < n; ++i) {
            delay.push(R[i]);
            const float r = late >= 1.f ? delay.read(late) : R[i];
            const float m = 0.5f * (L[i] + r);
            const float s = side.process(0.5f * (L[i] - r)) * p[Width];
            L[i] = m + s;
            R[i] = m - s;
        }
    }
};

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar Stereo", "Fx|Spatial", { 0xCE1D1865, 0xDD13E28E, 0xC84597ED, 0xC4E10463 }, false, false, "",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::plugins::table(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::plugins::StereoEffect()); } } })
