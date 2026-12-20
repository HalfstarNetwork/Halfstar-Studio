// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Reverb — VST3 plugin built with the Halfstar Plugin Kit.
#include "ReverbParams.h"
#include "halfstar/kit/Dsp.h"
#include "halfstar/kit/Vst3Plugin.h"

#include <array>

namespace halfstar::plugins {

using namespace halfstar::dsp;

// ---------------------------------------------------------------------------
// Reverb: 8 damped comb filters + 4 all-passes per channel
// (classic Schroeder/Moorer topology, our own tuning)
// ---------------------------------------------------------------------------
class ReverbEffect : public kit::Processor {
    struct Comb { DelayLine d; float store = 0; int len = 0; };
    struct AllPass { DelayLine d; int len = 0; };
    float sr = 48000;
    Comb combs[2][8];
    AllPass aps[2][4];
    DelayLine pre[2];
    Biquad wetHp;
    float lastLowCut = -1;
public:
    void prepare(float s) override {
        sr = s;
        static const int combT[8] = { 1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617 };
        static const int apT[4] = { 556, 441, 341, 225 };
        float k = sr / 44100.f;
        for (int c = 0; c < 2; ++c) {
            int spread = c * 23;
            for (int i = 0; i < 8; ++i) { combs[c][i].len = int((combT[i] + spread) * k); combs[c][i].d.resize(combs[c][i].len + 2); }
            for (int i = 0; i < 4; ++i) { aps[c][i].len = int((apT[i] + spread) * k); aps[c][i].d.resize(aps[c][i].len + 2); }
            pre[c].resize(int(sr * 0.13f));
        }
        lastLowCut = -1;
    }
    void reset() override {
        for (int c = 0; c < 2; ++c) {
            for (auto& cb : combs[c]) { cb.d.clear(); cb.store = 0; }
            for (auto& a : aps[c]) a.d.clear();
            pre[c].clear();
        }
        wetHp.reset();
    }
    void process(float* L, float* R, int n, const float* p, const kit::ProcessContext&, const kit::NoteEvent*, int) override {
        using namespace RevP;
        float fb = 0.7f + 0.28f * p[Size];
        float damp = p[Damping] * 0.6f;
        float width = p[Width], mix = p[Mix];
        float preD = std::max(1.f, p[PreDelay] * 0.001f * sr);
        if (p[LowCut] != lastLowCut) { wetHp.set(Biquad::HighPass, sr, p[LowCut], 0.707f); lastLowCut = p[LowCut]; }
        float w1 = width * 0.5f + 0.5f, w2 = (1 - width) * 0.5f;
        for (int i = 0; i < n; ++i) {
            float in = (L[i] + R[i]) * 0.5f * 0.03f;
            float out[2];
            for (int c = 0; c < 2; ++c) {
                pre[c].push(in);
                float x = pre[c].read(preD);
                float acc = 0;
                for (auto& cb : combs[c]) {
                    float y = cb.d.read(float(cb.len));
                    cb.store = y * (1 - damp) + cb.store * damp;
                    cb.d.push(x + cb.store * fb);
                    acc += y;
                }
                for (auto& a : aps[c]) {
                    float buf = a.d.read(float(a.len));
                    float y = -acc + buf;
                    a.d.push(acc + buf * 0.5f);
                    acc = y;
                }
                out[c] = wetHp.process(acc, c);
            }
            float wl = out[0] * w1 + out[1] * w2, wr = out[1] * w1 + out[0] * w2;
            L[i] = L[i] * (1 - mix) + wl * mix * 2.f;
            R[i] = R[i] * (1 - mix) + wr * mix * 2.f;
        }
    }
};

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar Reverb", "Fx|Reverb", { 0x7E6C09BF, 0x30AB4ECE, 0xB6492D24, 0xB1CA5BB9 }, false, false, "",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::params::reverb(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::plugins::ReverbEffect()); } } })
