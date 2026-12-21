// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Limiter — VST3 plugin built with the Halfstar Plugin Kit.
#include "LimiterParams.h"
#include "halfstar/kit/Dsp.h"
#include "halfstar/kit/Vst3Plugin.h"

#include <array>

namespace halfstar::plugins {

using namespace halfstar::dsp;

// ---------------------------------------------------------------------------
// Look-ahead limiter (5 ms) for the master bus
// ---------------------------------------------------------------------------
class LimiterEffect : public kit::Processor {
    float sr = 48000, env = 1.f, gr = 0;
    DelayLine d[2];
    int look = 240;
    std::vector<float> peakBuf;
    int peakPos = 0;
public:
    void prepare(float s) override {
        sr = s; look = int(sr * 0.005f);
        d[0].resize(look + 4); d[1].resize(look + 4);
        peakBuf.assign(size_t(look), 0.f); peakPos = 0; env = 1;
    }
    void reset() override { d[0].clear(); d[1].clear(); std::fill(peakBuf.begin(), peakBuf.end(), 0.f); env = 1; }
    float meter() const override { return gr; }
    int latency() const override { return look - 1; }   // the delay line reads its last sample at 1
    void process(float* L, float* R, int n, const float* p, const kit::ProcessContext&, const kit::NoteEvent*, int) override {
        using namespace LimP;
        float in = dbToGain(p[Gain]), ceil = dbToGain(p[Ceiling]);
        float rel = std::exp(-1.f / (sr * p[Release] * 0.001f));
        float attack = std::exp(-1.f / (sr * 0.0015f));
        float minG = 1;
        for (int i = 0; i < n; ++i) {
            float l = L[i] * in, r = R[i] * in;
            peakBuf[size_t(peakPos)] = std::max(std::abs(l), std::abs(r));
            peakPos = (peakPos + 1) % look;
            float peak = *std::max_element(peakBuf.begin(), peakBuf.end());
            float target = peak > ceil ? ceil / peak : 1.f;
            env = target < env ? target + (env - target) * attack : target + (env - target) * rel;
            d[0].push(l); d[1].push(r);
            float g = env;
            L[i] = std::clamp(d[0].read(float(look)) * g, -ceil, ceil);
            R[i] = std::clamp(d[1].read(float(look)) * g, -ceil, ceil);
            minG = std::min(minG, g);
        }
        gr = -gainToDb(minG);
    }
};

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar Limiter", "Fx|Dynamics|Mastering", { 0xF0B98761, 0x42A0425D, 0x9209E1D6, 0x939464BC }, false, false, "Gain reduction",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::params::limiter(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::plugins::LimiterEffect()); } } })
