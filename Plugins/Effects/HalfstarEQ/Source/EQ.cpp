// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar EQ — VST3 plugin built with the Halfstar Plugin Kit.
#include "EQParams.h"
#include "halfstar/kit/Dsp.h"
#include "halfstar/kit/Vst3Plugin.h"

#include <array>

namespace halfstar::plugins {

using namespace halfstar::dsp;

// ---------------------------------------------------------------------------
// EQ: low cut, low shelf, mid bell, high shelf, high cut
// ---------------------------------------------------------------------------
class EqEffect : public kit::Processor {
    float sr = 48000;
    Biquad hp, low, mid, high, lp;
    std::array<float, EqP::Count> last {};
    void update(const float* p) {
        using namespace EqP;
        hp.set(Biquad::HighPass, sr, p[LowCut], 0.707f);
        low.set(Biquad::LowShelf, sr, p[LowFreq], 0.707f, p[LowGain]);
        mid.set(Biquad::Peak, sr, p[MidFreq], p[MidQ], p[MidGain]);
        high.set(Biquad::HighShelf, sr, p[HighFreq], 0.707f, p[HighGain]);
        lp.set(Biquad::LowPass, sr, p[HighCut], 0.707f);
        std::copy(p, p + Count, last.begin());
    }
public:
    void prepare(float s) override { sr = s; last.fill(-1e9f); reset(); }
    void reset() override { hp.reset(); low.reset(); mid.reset(); high.reset(); lp.reset(); }
    void process(float* L, float* R, int n, const float* p, const kit::ProcessContext&, const kit::NoteEvent*, int) override {
        using namespace EqP;
        if (!std::equal(p, p + Count, last.begin())) update(p);
        bool useHp = p[LowCut] > 21.f, useLow = std::abs(p[LowGain]) > 0.05f, useMid = std::abs(p[MidGain]) > 0.05f;
        bool useHigh = std::abs(p[HighGain]) > 0.05f, useLp = p[HighCut] < 19900.f;
        for (int i = 0; i < n; ++i) {
            for (int c = 0; c < 2; ++c) {
                float x = c == 0 ? L[i] : R[i];
                if (useHp) x = hp.process(x, c);
                if (useLow) x = low.process(x, c);
                if (useMid) x = mid.process(x, c);
                if (useHigh) x = high.process(x, c);
                if (useLp) x = lp.process(x, c);
                (c == 0 ? L[i] : R[i]) = x;
            }
        }
    }
};

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar EQ", "Fx|EQ", { 0xA4F1BA24, 0x4B2B4A65, 0xB2FEFD09, 0x4CCD178F }, false, false, "",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::params::eq(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::plugins::EqEffect()); } } })
