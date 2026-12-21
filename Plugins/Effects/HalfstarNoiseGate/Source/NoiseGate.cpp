// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Noise Gate — VST3 plugin built with the Halfstar Plugin Kit.
#include "halfstar/kit/Dsp.h"
#include "halfstar/kit/Vst3Plugin.h"

namespace halfstar::plugins {

using namespace halfstar::dsp;

namespace NoiseGateP { enum { Threshold, Closed, Attack, Hold, Release, ListenAbove, Key, Count }; }

static const kit::ParamTable& table() {
    using namespace kit;
    static const ParamTable t = {
        P("Threshold", -80, 0, -40, Kind::Linear, "dB", "Gate"),
        P("Closed", -80, 0, -60, Kind::Linear, "dB", "Gate"),
        P("Attack", 0.1f, 50, 1, Kind::Log, "ms", "Movement"),
        P("Hold", 0, 500, 40, Kind::Linear, "ms", "Movement"),
        P("Release", 5, 1000, 120, Kind::Log, "ms", "Movement"),
        P("Listen above", 20, 2000, 20, Kind::Log, "Hz", "What it hears"),
        P("Key (track)", 0, 128, 0, Kind::Int, "track", "What it hears"),
    };
    return t;
}

class NoiseGate : public kit::Processor {
    static constexpr float HYSTERESIS = 4.f;    // dB between opening and closing: no flutter around the threshold
    float sr = 48000, env = 0, gain = 1, reduction = 0;
    int held = 0;
    bool open = true;
    Biquad ear;
public:
    void prepare(float s) override { sr = s; reset(); }
    // Open to begin with: the first hit of a song is not cut
    void reset() override { env = 0; gain = 1; held = 0; open = true; ear.reset(); }
    float meter() const override { return reduction; }
    void process(float* L, float* R, int n, const float* p, const kit::ProcessContext& ctx, const kit::NoteEvent*, int) override {
        using namespace NoiseGateP;
        const bool side = p[Key] >= 0.5f && ctx.sideL;
        const float opens = dbToGain(p[Threshold]), closes = dbToGain(p[Threshold] - HYSTERESIS), floor = p[Closed] <= -79.9f ? 0.f : dbToGain(p[Closed]);
        const float attack = 1.f - std::exp(-1.f / (sr * p[Attack] * 0.001f)), release = 1.f - std::exp(-1.f / (sr * p[Release] * 0.001f));
        const float fall = std::exp(-1.f / (sr * 0.01f));
        const int hold = int(p[Hold] * 0.001f * sr);
        ear.set(Biquad::HighPass, sr, p[ListenAbove], 0.7071f);
        for (int i = 0; i < n; ++i) {
            const float x = side ? ctx.sideL[i] : L[i], y = side ? ctx.sideR[i] : R[i];
            env = std::max(std::max(std::abs(ear.process(x, 0)), std::abs(ear.process(y, 1))), env * fall);
            if (env >= opens) { open = true; held = hold; }
            else if (env < closes && open && --held <= 0) open = false;
            const float target = open ? 1.f : floor;
            gain += (target - gain) * (target > gain ? attack : release);
            L[i] *= gain;
            R[i] *= gain;
        }
        reduction = -gainToDb(gain);
    }
};

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar Noise Gate", "Fx|Dynamics", { 0xC726F67C, 0x4F54433D, 0xA019CDB2, 0x921A0008 }, false, true, "Gain reduction",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::plugins::table(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::plugins::NoiseGate()); } } })
