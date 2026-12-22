// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Saturation — VST3 plugin built with the Halfstar Plugin Kit.
#include "SaturationParams.h"
#include "halfstar/kit/Dsp.h"
#include "halfstar/kit/Vst3Plugin.h"

#include <array>

namespace halfstar::plugins {

using namespace halfstar::dsp;

// ---------------------------------------------------------------------------
// Saturation: soft (tanh), hard (clipping), tube (asymmetric), bitcrush
// ---------------------------------------------------------------------------
class SaturationEffect : public kit::Processor {
    float sr = 48000;
    Svf tone[2];
    float hold[2] = { 0, 0 };
    int holdCount = 0;
public:
    void prepare(float s) override { sr = s; }
    void reset() override { tone[0].reset(); tone[1].reset(); hold[0] = hold[1] = 0; holdCount = 0; }
    void process(float* L, float* R, int n, const float* p, const kit::ProcessContext&, const kit::NoteEvent*, int) override {
        using namespace SatP;
        int type = int(p[Type]);
        float drive = 1.f + p[Drive] * 24.f;
        float out = dbToGain(p[Output]), mix = p[Mix];
        float comp = 1.f / std::sqrt(drive);
        tone[0].set(sr, p[Tone], 0); tone[1].set(sr, p[Tone], 0);
        int crushStep = 1 + int(p[Drive] * 30.f);
        float bits = 16.f - p[Drive] * 12.f, q = std::pow(2.f, bits);
        for (int i = 0; i < n; ++i) {
            float* s[2] = { &L[i], &R[i] };
            if (type == 3 && holdCount++ % crushStep == 0) { hold[0] = L[i]; hold[1] = R[i]; }
            for (int c = 0; c < 2; ++c) {
                float x = *s[c], y;
                switch (type) {
                case 1: y = std::clamp(x * drive, -1.f, 1.f) * (comp + 0.3f); break;
                case 2: { float v = x * drive; y = (v >= 0 ? std::tanh(v) : std::tanh(v * 0.7f) / 0.7f * 0.8f) * (comp + 0.3f); break; }
                case 3: y = std::round(hold[c] * q) / q; break;
                default: y = std::tanh(x * drive) * (comp + 0.3f); break;
                }
                y = tone[c].process(y);
                *s[c] = (x * (1 - mix) + y * mix) * out;
            }
        }
    }
};

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar Saturation", "Fx|Distortion", { 0xB89CCB09, 0xC00A49AE, 0xB1976AA1, 0x5FD20639 }, false, false, "",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::params::saturation(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::plugins::SaturationEffect()); } } })
