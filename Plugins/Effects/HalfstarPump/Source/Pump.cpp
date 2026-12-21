// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Pump — VST3 plugin built with the Halfstar Plugin Kit.
#include "halfstar/kit/Dsp.h"
#include "halfstar/kit/Vst3Plugin.h"

namespace halfstar::plugins {

namespace PumpP { enum { Amount, Rate, Attack, Release, Curve, Offset, Count }; }

static const kit::ParamTable& table() {
    using namespace kit;
    static const ParamTable t = {
        P("Amount", 0, 1, 0.8f, Kind::Linear, "%", "Pump"),
        C("Rate", { "1/2", "1/4", "1/8", "1/16", "1/4 dotted" }, 1, "Pump"),
        P("Attack", 0, 0.3f, 0.02f, Kind::Linear, "%", "Shape"),
        P("Release", 0.1f, 1, 0.65f, Kind::Linear, "%", "Shape"),
        P("Curve", 0, 1, 0.5f, Kind::Linear, "%", "Shape"),
        P("Offset", 0, 1, 0, Kind::Linear, "%", "Shape"),
    };
    return t;
}

class PumpEffect : public kit::Processor {
    dsp::Smoothed gain;
public:
    void prepare(float sr) override { gain.setTime(sr, 0.0015f); gain.reset(1.f); }
    void reset() override { gain.reset(1.f); }
    void process(float* L, float* R, int n, const float* p, const kit::ProcessContext& ctx, const kit::NoteEvent*, int) override {
        using namespace PumpP;
        static const double beats[] = { 2.0, 1.0, 0.5, 0.25, 1.5 };
        const double length = beats[std::clamp(int(p[Rate]), 0, 4)];
        const double step = ctx.bpm / 60.0 / ctx.sampleRate / length;
        double pos = ctx.ppqPosition / length + p[Offset];
        const float attack = std::max(0.001f, p[Attack]), release = p[Release];
        const float power = 0.5f + p[Curve] * 3.f;
        for (int i = 0; i < n; ++i, pos += step) {
            float shape = 1.f; // full level when the transport is stopped
            if (ctx.playing) {
                const float t = float(pos - std::floor(pos));
                if (t < attack) shape = 1.f - t / attack;
                else shape = std::pow(std::min(1.f, (t - attack) / std::max(0.01f, release * (1.f - attack))), power);
            }
            gain.target = 1.f - p[Amount] * (1.f - shape);
            const float g = gain.next();
            L[i] *= g;
            R[i] *= g;
        }
    }
};

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar Pump", "Fx|Dynamics", { 0x94F4D3A6, 0x43A8BC18, 0xE7E22415, 0xF34C34E7 }, false, false, "",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::plugins::table(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::plugins::PumpEffect()); } } })
