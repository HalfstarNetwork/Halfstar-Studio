// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Filter — VST3 plugin built with the Halfstar Plugin Kit.
#include "FilterParams.h"
#include "halfstar/kit/Dsp.h"
#include "halfstar/kit/Vst3Plugin.h"

#include <array>

namespace halfstar::plugins {

using namespace halfstar::dsp;

// ---------------------------------------------------------------------------
// Resonant filter (great for automated build-ups)
// ---------------------------------------------------------------------------
class FilterEffect : public kit::Processor {
    float sr = 48000;
    Svf f[2];
    Smoothed freq;
public:
    void prepare(float s) override { sr = s; freq.setTime(sr, 0.01f); reset(); }
    void reset() override { f[0].reset(); f[1].reset(); freq.reset(-1); }
    void process(float* L, float* R, int n, const float* p, const kit::ProcessContext&, const kit::NoteEvent*, int) override {
        using namespace FiltP;
        int mode = int(p[Type]);
        freq.target = p[Freq];
        if (freq.cur < 0) freq.reset(freq.target);      // starts where it is, without a sweep
        float mix = p[Mix];
        for (int i = 0; i < n; i += 16) {
            int m = std::min(16, n - i);
            float fr = 0; for (int k = 0; k < m; ++k) fr = freq.next();
            f[0].set(sr, fr, p[Resonance]); f[1].set(sr, fr, p[Resonance]);
            for (int k = i; k < i + m; ++k) {
                L[k] = L[k] * (1 - mix) + f[0].process(L[k], mode) * mix;
                R[k] = R[k] * (1 - mix) + f[1].process(R[k], mode) * mix;
            }
        }
    }
};

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar Filter", "Fx|Filter", { 0xF36C8EB6, 0xAF804688, 0xBCD16A8D, 0xD2B73EEC }, false, false, "",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::params::filter(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::plugins::FilterEffect()); } } })
