// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Multiband — VST3 plugin built with the Halfstar Plugin Kit.
#include "halfstar/kit/Dsp.h"
#include "halfstar/kit/Vst3Plugin.h"

namespace halfstar::plugins {

using namespace halfstar::dsp;

namespace MultiP { enum { Depth, Time, Upward, Low, Mid, High, LowCross, HighCross, Output, Count }; }

static const kit::ParamTable& table() {
    using namespace kit;
    static const ParamTable t = {
        P("Depth", 0, 1, 0.4f, Kind::Linear, "%", "Compression"),
        P("Time", 0.25f, 4, 1, Kind::Log, "x", "Compression"),
        P("Upward", 0, 1, 0.7f, Kind::Linear, "%", "Compression"),
        P("Low", -12, 12, 0, Kind::Linear, "dB", "Bands"),
        P("Mid", -12, 12, 0, Kind::Linear, "dB", "Bands"),
        P("High", -12, 12, 0, Kind::Linear, "dB", "Bands"),
        P("Low split", 60, 400, 120, Kind::Log, "Hz", "Bands"),
        P("High split", 1000, 8000, 2500, Kind::Log, "Hz", "Bands"),
        P("Output", -12, 12, 0, Kind::Linear, "dB", "Output"),
    };
    return t;
}

class MultibandEffect : public kit::Processor {
    // Linkwitz-Riley 4th order crossovers: two Butterworth sections in a row
    struct Split {
        Biquad lp[2], hp[2];
        void set(float sr, float f) {
            for (auto& b : lp) b.set(Biquad::LowPass, sr, f, 0.7071f);
            for (auto& b : hp) b.set(Biquad::HighPass, sr, f, 0.7071f);
        }
        float low(float x, int c) { return lp[1].process(lp[0].process(x, c), c); }
        float high(float x, int c) { return hp[1].process(hp[0].process(x, c), c); }
        void reset() { for (auto& b : lp) b.reset(); for (auto& b : hp) b.reset(); }
    };
    float sr = 48000;
    Split lowSplit, highSplit, align; // align: keeps the low band in phase with the other two
    float env[3] = {};
    float gain[3] = { 1, 1, 1 };
public:
    void prepare(float s) override { sr = s; reset(); }
    void reset() override {
        lowSplit.reset(); highSplit.reset(); align.reset();
        for (int b = 0; b < 3; ++b) { env[b] = 0; gain[b] = 1; }
    }
    void process(float* L, float* R, int n, const float* p, const kit::ProcessContext&, const kit::NoteEvent*, int) override {
        using namespace MultiP;
        lowSplit.set(sr, p[LowCross]);
        highSplit.set(sr, p[HighCross]);
        align.set(sr, p[HighCross]);
        const float depth = p[Depth];
        const float bandGain[3] = { dbToGain(p[Low]), dbToGain(p[Mid]), dbToGain(p[High]) };
        const float out = dbToGain(p[Output]);
        static const float attackMs[3] = { 20.f, 10.f, 5.f }, releaseMs[3] = { 220.f, 140.f, 90.f };
        float att[3], rel[3];
        for (int b = 0; b < 3; ++b) {
            att[b] = std::exp(-1.f / (0.001f * attackMs[b] * p[Time] * sr));
            rel[b] = std::exp(-1.f / (0.001f * releaseMs[b] * p[Time] * sr));
        }
        for (int i = 0; i < n; ++i) {
            const float in[2] = { L[i], R[i] };
            float band[3][2];
            for (int c = 0; c < 2; ++c) {
                const float low = lowSplit.low(in[c], c), rest = lowSplit.high(in[c], c);
                band[0][c] = align.low(low, c) + align.high(low, c);
                band[1][c] = highSplit.low(rest, c);
                band[2][c] = highSplit.high(rest, c);
            }
            float sum[2] = { 0, 0 };
            for (int b = 0; b < 3; ++b) {
                const float level = std::max(std::abs(band[b][0]), std::abs(band[b][1]));
                env[b] = level + (env[b] - level) * (level > env[b] ? att[b] : rel[b]);
                if ((i & 15) == 0) {
                    const float db = gainToDb(env[b]);
                    float change = 0;
                    if (db > -24.f) change = (-24.f - db) * 0.75f;                                    // loud: down
                    else if (db > -70.f) change = std::min(24.f, (-30.f - db) * 0.6f) * p[Upward];    // quiet: up
                    if (change > 0 && db < -55.f) change *= std::max(0.f, (db + 70.f) / 15.f);        // leave silence alone
                    if (db > -30.f && db <= -24.f) change = 0;
                    gain[b] += (dbToGain((change + 8.f) * depth) - gain[b]) * 0.12f;                  // 8 dB make-up
                }
                for (int c = 0; c < 2; ++c) sum[c] += band[b][c] * gain[b] * bandGain[b];
            }
            L[i] = sum[0] * out;
            R[i] = sum[1] * out;
        }
    }
};

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar Multiband", "Fx|Dynamics", { 0xD0F20D4F, 0x90DD45A6, 0xC540AB66, 0xC562DA65 }, false, false, "",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::plugins::table(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::plugins::MultibandEffect()); } } })
