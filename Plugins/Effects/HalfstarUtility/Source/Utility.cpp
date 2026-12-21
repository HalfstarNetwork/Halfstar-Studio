// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Utility — VST3 plugin built with the Halfstar Plugin Kit.
#include "halfstar/kit/Dsp.h"
#include "halfstar/kit/Vst3Plugin.h"

namespace halfstar::plugins {

using namespace halfstar::dsp;

namespace UtilityP { enum { Gain, Channels, FlipLeft, FlipRight, LowCut, Count }; }

static const kit::ParamTable& table() {
    using namespace kit;
    static const ParamTable t = {
        P("Gain", -36, 24, 0, Kind::Linear, "dB", "Level"),
        C("Channels", { "Stereo", "Mono", "Left only", "Right only", "Swap" }, 0, "Stereo"),
        B("Flip left", false, "Phase"),
        B("Flip right", false, "Phase"),
        B("Rumble filter", false, "Level"),
    };
    return t;
}

class UtilityEffect : public kit::Processor {
    float sr = 48000;
    Biquad rumble;
    // How much of each side goes to each side: every switch is a slide, not a click
    Smoothed ll, lr, rl, rr;
    bool first = true;
public:
    void prepare(float s) override {
        sr = s;
        for (Smoothed* g : { &ll, &lr, &rl, &rr }) g->setTime(sr, 0.01f);
        rumble.set(Biquad::HighPass, sr, 25, 0.7071f);
        reset();
    }
    void reset() override { rumble.reset(); first = true; }
    void process(float* L, float* R, int n, const float* p, const kit::ProcessContext&, const kit::NoteEvent*, int) override {
        using namespace UtilityP;
        const float g = dbToGain(p[Gain]), left = p[FlipLeft] >= 0.5f ? -g : g, right = p[FlipRight] >= 0.5f ? -g : g;
        float m[4] = { 1, 0, 0, 1 };    // left from left, left from right, right from left, right from right
        switch (int(p[Channels] + 0.5f)) {
        case 1: m[0] = m[1] = m[2] = m[3] = 0.5f; break;
        case 2: m[2] = 1; m[3] = 0; break;
        case 3: m[0] = 0; m[1] = 1; break;
        case 4: m[0] = m[3] = 0; m[1] = m[2] = 1; break;
        default: break;
        }
        ll.target = m[0] * left; lr.target = m[1] * right;
        rl.target = m[2] * left; rr.target = m[3] * right;
        if (first) { for (Smoothed* s : { &ll, &lr, &rl, &rr }) s->reset(s->target); first = false; }
        const bool cut = p[LowCut] >= 0.5f;
        for (int i = 0; i < n; ++i) {
            // the filter always listens, so that turning it on starts from the sound that plays
            const float fl = rumble.process(L[i], 0), fr = rumble.process(R[i], 1);
            const float l = cut ? fl : L[i], r = cut ? fr : R[i];
            L[i] = l * ll.next() + r * lr.next();
            R[i] = l * rl.next() + r * rr.next();
        }
    }
};

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar Utility", "Fx|Tools", { 0x61874F54, 0x3133CB68, 0x8E58AAA6, 0xD280F93E }, false, false, "",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::plugins::table(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::plugins::UtilityEffect()); } } })
