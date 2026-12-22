// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Compressor — VST3 plugin built with the Halfstar Plugin Kit.
#include "CompressorParams.h"
#include "halfstar/kit/Dsp.h"
#include "halfstar/kit/Vst3Plugin.h"

#include <array>

namespace halfstar::plugins {

using namespace halfstar::dsp;

// ---------------------------------------------------------------------------
// Compressor (smoothed peak detection, soft knee) with external sidechain
// ---------------------------------------------------------------------------
class CompressorEffect : public kit::Processor {
    float sr = 48000, env = 0, gr = 0;
public:
    void prepare(float s) override { sr = s; env = 0; }
    void reset() override { env = 0; }
    float meter() const override { return gr; }
    void process(float* L, float* R, int n, const float* p, const kit::ProcessContext& ctx, const kit::NoteEvent*, int) override {
        using namespace CompP;
        float thr = p[Threshold], ratio = std::max(1.f, p[Ratio]);
        float att = std::exp(-1.f / (sr * p[Attack] * 0.001f));
        float rel = std::exp(-1.f / (sr * p[Release] * 0.001f));
        float makeup = dbToGain(p[Makeup]), mix = p[Mix];
        bool side = p[Sidechain] >= 0.5f && ctx.sideL;
        const float knee = 6.f;
        // Nothing happens below the knee: logarithms are for what is louder (a little margin for rounding)
        const float quiet = dbToGain(thr - knee / 2 - 0.01f);
        float maxGr = 0;
        for (int i = 0; i < n; ++i) {
            float det = side ? std::max(std::abs(ctx.sideL[i]), std::abs(ctx.sideR[i]))
                             : std::max(std::abs(L[i]), std::abs(R[i]));
            float coef = det > env ? att : rel;
            env = det + (env - det) * coef;
            float over = env < quiet ? -knee : gainToDb(env) - thr, red = 0;
            if (over > knee / 2) red = over * (1 - 1 / ratio);
            else if (over > -knee / 2) { float x = over + knee / 2; red = (1 - 1 / ratio) * x * x / (2 * knee); }
            maxGr = std::max(maxGr, red);
            float g = red > 0 ? dbToGain(-red) * makeup : makeup;
            L[i] = L[i] * (1 - mix) + L[i] * g * mix;
            R[i] = R[i] * (1 - mix) + R[i] * g * mix;
        }
        gr = maxGr;
    }
};

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar Compressor", "Fx|Dynamics", { 0xB4AF78BF, 0x34174FD4, 0x874455E5, 0x99AE85AE }, false, true, "Gain reduction",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::params::compressor(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::plugins::CompressorEffect()); } } })
