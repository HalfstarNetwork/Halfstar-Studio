// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Tremolo — VST3 plugin built with the Halfstar Plugin Kit.
#include "halfstar/kit/Dsp.h"
#include "halfstar/kit/Vst3Plugin.h"

namespace halfstar::plugins {

using namespace halfstar::dsp;

namespace TremoloP { enum { Shape, Rate, Sync, Depth, Pan, Smooth, Count }; }

// Speeds in time with the song: length of one cycle in beats
static const char* const kSyncNames[] = { "Free", "8 bars", "4 bars", "2 bars", "1 bar", "1/2", "1/4", "1/8", "1/8 T", "1/16" };
static const double kSyncBeats[] = { 0, 32, 16, 8, 4, 2, 1, 0.5, 1.0 / 3.0, 0.25 };

static const kit::ParamTable& table() {
    using namespace kit;
    static const ParamTable t = {
        C("Shape", { "Sine", "Triangle", "Square", "Fall", "Rise" }, 0, "Movement"),
        P("Rate", 0.05f, 20, 4, Kind::Log, "Hz", "Movement"),
        C("Sync", std::vector<std::string>(std::begin(kSyncNames), std::end(kSyncNames)), 7, "Movement"),
        P("Depth", 0, 1, 0.6f, Kind::Linear, "%", "Tremolo"),
        P("Auto-pan", 0, 1, 0, Kind::Linear, "%", "Tremolo"),
        P("Smooth", 0.0005f, 0.05f, 0.003f, Kind::Log, "s", "Tremolo"),
    };
    return t;
}

class Tremolo : public kit::Processor {
    float sr = 48000;
    double phase = 0;
    Smoothed gain[2];
    bool fresh = true;
    // 0 (silent) to 1 (full), loudest at the start of the cycle
    static float wave(int shape, double x) {
        x -= std::floor(x);
        switch (shape) {
        case 1: return float(std::abs(2.0 * x - 1.0));
        case 2: return x < 0.5 ? 1.f : 0.f;
        case 3: return float(1.0 - x);
        case 4: return float(x);
        default: return 0.5f + 0.5f * fastSine(float(x + 0.25));
        }
    }
public:
    void prepare(float s) override { sr = s; reset(); }
    void reset() override { phase = 0; fresh = true; }
    void process(float* L, float* R, int n, const float* p, const kit::ProcessContext& ctx, const kit::NoteEvent*, int) override {
        using namespace TremoloP;
        const int shape = int(p[Shape]);
        const double beats = kSyncBeats[std::clamp(int(p[Sync]), 0, int(std::size(kSyncBeats)) - 1)];
        const double step = beats > 0 ? ctx.bpm / 60.0 / beats / sr : p[Rate] / sr;
        if (beats > 0 && ctx.playing) phase = ctx.ppqPosition / beats;
        phase -= std::floor(phase);
        for (Smoothed& g : gain) g.setTime(sr, p[Smooth]);
        float* io[2] = { L, R };
        for (int i = 0; i < n; ++i)
            for (int ch = 0; ch < 2; ++ch) {
                // auto-pan: the right side is half a cycle behind the left one
                gain[ch].target = 1.f - p[Depth] * (1.f - wave(shape, phase + i * step + ch * 0.5 * p[Pan]));
                if (fresh) { gain[ch].cur = gain[ch].target; fresh = ch == 0; }
                io[ch][i] *= gain[ch].next();
            }
        phase += n * step;
    }
};

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar Tremolo", "Fx|Modulation", { 0xE156330D, 0x895D49AD, 0x9824EA11, 0x475A6881 }, false, false, "",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::plugins::table(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::plugins::Tremolo()); } } })
