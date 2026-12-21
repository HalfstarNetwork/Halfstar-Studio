// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Phaser — VST3 plugin built with the Halfstar Plugin Kit.
#include "halfstar/kit/Dsp.h"
#include "halfstar/kit/Vst3Plugin.h"

namespace halfstar::plugins {

using namespace halfstar::dsp;

namespace PhaserP { enum { Type, Rate, Sync, Depth, Centre, Feedback, Stereo, Mix, Count }; }

// Speeds in time with the song: length of one cycle in beats
static const char* const kSyncNames[] = { "Free", "8 bars", "4 bars", "2 bars", "1 bar", "1/2", "1/4", "1/8", "1/8 T", "1/16" };
static const double kSyncBeats[] = { 0, 32, 16, 8, 4, 2, 1, 0.5, 1.0 / 3.0, 0.25 };

static const kit::ParamTable& table() {
    using namespace kit;
    static const ParamTable t = {
        C("Type", { "Phaser 4", "Phaser 8", "Phaser 12", "Flanger" }, 1, "Phaser"),
        P("Rate", 0.02f, 8, 0.3f, Kind::Log, "Hz", "Movement"),
        C("Sync", std::vector<std::string>(std::begin(kSyncNames), std::end(kSyncNames)), 0, "Movement"),
        P("Depth", 0, 1, 0.7f, Kind::Linear, "%", "Movement"),
        P("Centre", 200, 4000, 900, Kind::Log, "Hz", "Phaser"),
        P("Feedback", -0.95f, 0.95f, 0.45f, Kind::Linear, "%", "Phaser"),
        P("Stereo", 0, 1, 0.25f, Kind::Linear, "%", "Movement"),
        P("Mix", 0, 1, 0.5f, Kind::Linear, "%", "Phaser"),
    };
    return t;
}

class Phaser : public kit::Processor {
    static constexpr int kMaxStages = 12;
    struct Side {
        float state[kMaxStages] = {};
        float back = 0;
        DelayLine delay;
    };
    float sr = 48000;
    double phase = 0;
    Side side[2];
    Smoothed centre, depth;
public:
    void prepare(float s) override {
        sr = s;
        for (Side& x : side) x.delay.resize(int(sr * 0.03f) + 8);
        centre.setTime(sr, 0.05f);
        depth.setTime(sr, 0.05f);
        reset();
    }
    void reset() override {
        phase = 0;
        for (Side& x : side) { std::fill(std::begin(x.state), std::end(x.state), 0.f); x.back = 0; x.delay.clear(); }
        centre.reset(-1);
    }
    void process(float* L, float* R, int n, const float* p, const kit::ProcessContext& ctx, const kit::NoteEvent*, int) override {
        using namespace PhaserP;
        const int type = std::clamp(int(p[Type]), 0, 3), stages = type == 0 ? 4 : type == 1 ? 8 : 12;
        const double beats = kSyncBeats[std::clamp(int(p[Sync]), 0, int(std::size(kSyncBeats)) - 1)];
        const double step = beats > 0 ? ctx.bpm / 60.0 / beats / sr : p[Rate] / sr;
        if (beats > 0 && ctx.playing) phase = ctx.ppqPosition / beats;      // the same place in the song, each time
        phase -= std::floor(phase);
        if (centre.cur < 0) { centre.reset(std::log2(p[Centre])); depth.reset(p[Depth]); }
        centre.target = std::log2(p[Centre]);
        depth.target = p[Depth];
        float* io[2] = { L, R };
        const float mix = p[Mix], feedback = p[Feedback];
        float coef[2] = {};
        for (int i = 0; i < n; ++i) {
            const float c = centre.next(), d = depth.next();
            for (int ch = 0; ch < 2; ++ch) {
                Side& x = side[ch];
                const float in = io[ch][i];
                float wet;
                // two octaves up and down around the centre
                const auto sweep = [&] { return std::exp2(c + 2.f * d * fastSine(float(phase + i * step + ch * 0.5 * p[Stereo]))); };
                if (type == 3) {
                    // a flanger notch at the centre frequency is a delay of half its period
                    x.delay.push(in + softClip(x.back * feedback));
                    wet = x.back = x.delay.read(std::clamp(0.5f * sr / sweep(), 1.f, sr * 0.029f));
                } else {
                    if (i % 16 == 0) {
                        const float t = std::tan(PI * std::min(sweep(), sr * 0.45f) / sr);
                        coef[ch] = (t - 1.f) / (t + 1.f);
                    }
                    wet = in + softClip(x.back * feedback);
                    for (int k = 0; k < stages; ++k) {
                        const float y = coef[ch] * wet + x.state[k];
                        x.state[k] = wet - coef[ch] * y;
                        wet = y;
                    }
                    x.back = wet;
                }
                io[ch][i] = in * (1.f - mix) + wet * mix;
            }
        }
        phase += n * step;
    }
};

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar Phaser", "Fx|Modulation", { 0xCA27AB4B, 0x90874858, 0xA76A9BEB, 0x065B746A }, false, false, "",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::plugins::table(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::plugins::Phaser()); } } })
