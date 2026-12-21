// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar De-esser — VST3 plugin built with the Halfstar Plugin Kit.
//
// What is above the chosen frequency is watched, and turned down by a shelf while it is loud.
// The rest of the time the shelf is flat and the sound goes through untouched.
#include "halfstar/kit/Dsp.h"
#include "halfstar/kit/Vst3Plugin.h"

namespace halfstar::plugins {

using namespace halfstar::dsp;

namespace DeEssP { enum { Frequency, Threshold, Range, Listen, Count }; }

static const kit::ParamTable& table() {
    using namespace kit;
    static const ParamTable t = {
        P("Frequency", 2000, 12000, 5500, Kind::Log, "Hz", "De-esser"),
        P("Threshold", -60, 0, -30, Kind::Linear, "dB", "De-esser"),
        P("Range", 0, 24, 8, Kind::Linear, "dB", "De-esser"),
        B("Listen", false, "De-esser"),
    };
    return t;
}

class DeEsser : public kit::Processor {
    // High shelf whose gain moves from sample to sample (state variable filter, A. Simper)
    struct Shelf {
        float ic1 = 0, ic2 = 0;
        float process(float x, float g, float A) {
            constexpr float k = 1.41421356f;
            const float a1 = 1.f / (1.f + g * (g + k)), a2 = g * a1, a3 = g * a2;
            const float v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2 * v1 - ic1;
            ic2 = 2 * v2 - ic2;
            return A * A * x + k * (1 - A) * A * v1 + (1 - A * A) * v2;
        }
    };
    float sr = 48000, env = 0, gain = 1, gr = 0;
    Biquad high;
    Shelf shelf[2];
public:
    void prepare(float s) override { sr = s; reset(); }
    void reset() override { high.reset(); shelf[0] = shelf[1] = {}; env = 0; gain = 1; gr = 0; }
    float meter() const override { return gr; }
    void process(float* L, float* R, int n, const float* p, const kit::ProcessContext&, const kit::NoteEvent*, int) override {
        using namespace DeEssP;
        high.set(Biquad::HighPass, sr, p[Frequency], 0.7071f);
        const float w = std::tan(PI * std::min(p[Frequency], sr * 0.45f) / sr);
        const float threshold = dbToGain(p[Threshold]), least = dbToGain(-p[Range]);
        const float fall = std::exp(-1.f / (sr * 0.008f));      // the detector holds between two waves
        const float down = std::exp(-1.f / (sr * 0.001f)), up = std::exp(-1.f / (sr * 0.06f));
        const bool listen = p[Listen] >= 0.5f;
        float lowest = 1;
        for (int i = 0; i < n; ++i) {
            const float hl = high.process(L[i], 0), hr = high.process(R[i], 1);
            env = std::max(std::max(std::abs(hl), std::abs(hr)), env * fall);
            const float target = env > threshold ? std::max(threshold / env, least) : 1.f;
            gain = target + (gain - target) * (target < gain ? down : up);
            lowest = std::min(lowest, gain);
            const float A = std::sqrt(gain), g = w * std::sqrt(A);
            const float l = shelf[0].process(L[i], g, A), r = shelf[1].process(R[i], g, A);
            L[i] = listen ? hl : l;
            R[i] = listen ? hr : r;
        }
        gr = -gainToDb(lowest);
    }
};

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar De-esser", "Fx|Dynamics", { 0x8F8D475E, 0xB2AA4EA6, 0xA48638E0, 0xAAA85273 }, false, false, "Gain reduction",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::plugins::table(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::plugins::DeEsser()); } } })
