// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Chorus — VST3 plugin built with the Halfstar Plugin Kit.
#include "ChorusParams.h"
#include "halfstar/kit/Dsp.h"
#include "halfstar/kit/Vst3Plugin.h"

#include <array>

namespace halfstar::plugins {

using namespace halfstar::dsp;

// ---------------------------------------------------------------------------
// Stereo chorus (two delay lines modulated in quadrature)
// ---------------------------------------------------------------------------
class ChorusEffect : public kit::Processor {
    float sr = 48000;
    DelayLine d[2];
    double ph = 0;
public:
    void prepare(float s) override { sr = s; d[0].resize(int(sr * 0.05f)); d[1].resize(int(sr * 0.05f)); }
    void reset() override { d[0].clear(); d[1].clear(); ph = 0; }
    void process(float* L, float* R, int n, const float* p, const kit::ProcessContext&, const kit::NoteEvent*, int) override {
        using namespace ChoP;
        double inc = p[Rate] / sr;
        float base = 0.012f * sr, depth = p[Depth] * 0.006f * sr, mix = p[Mix];
        for (int i = 0; i < n; ++i) {
            float ml = std::sin(float(ph) * TWO_PI), mr = std::cos(float(ph) * TWO_PI);
            ph += inc; if (ph >= 1) ph -= 1;
            d[0].push(L[i]); d[1].push(R[i]);
            float wl = d[0].read(base + ml * depth), wr = d[1].read(base + mr * depth);
            L[i] = L[i] * (1 - mix * 0.5f) + wl * mix;
            R[i] = R[i] * (1 - mix * 0.5f) + wr * mix;
        }
    }
};

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar Chorus", "Fx|Modulation", { 0x37EAA8B2, 0x1CF14D56, 0x93D04B86, 0x7F73A32D }, false, false, "",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::params::chorus(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::plugins::ChorusEffect()); } } })
