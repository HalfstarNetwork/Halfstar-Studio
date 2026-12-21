// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Delay — VST3 plugin built with the Halfstar Plugin Kit.
#include "DelayParams.h"
#include "halfstar/kit/Dsp.h"
#include "halfstar/kit/Vst3Plugin.h"

#include <array>

namespace halfstar::plugins {

using namespace halfstar::dsp;

// ---------------------------------------------------------------------------
// Tempo-synced delay, ping-pong, filtered feedback
// ---------------------------------------------------------------------------
class DelayEffect : public kit::Processor {
    float sr = 48000;
    DelayLine d[2];
    Svf tone[2];
    Smoothed time;
public:
    void prepare(float s) override {
        sr = s; d[0].resize(int(sr * 4.5f)); d[1].resize(int(sr * 4.5f));
        time.setTime(sr, 0.1f); reset();
    }
    void reset() override { d[0].clear(); d[1].clear(); tone[0].reset(); tone[1].reset(); time.reset(-1); }
    void process(float* L, float* R, int n, const float* p, const kit::ProcessContext& ctx, const kit::NoteEvent*, int) override {
        using namespace DelP;
        static const float beats[] = { 1.f, 0.5f, 0.75f, 0.25f, 2.f / 3.f, 1.f / 3.f, 2.f };
        int ti = std::clamp(int(p[Time]), 0, 6);
        time.target = std::min(float(sr * 4.4f), float(60.0 / ctx.bpm) * beats[ti] * sr);
        if (time.cur < 0) time.reset(time.target);     // it glides when it is changed, not on the first echo
        float fb = p[Feedback], mix = p[Mix];
        bool pp = p[PingPong] >= 0.5f;
        tone[0].set(sr, p[Tone], 0.f); tone[1].set(sr, p[Tone], 0.f);
        for (int i = 0; i < n; ++i) {
            float t = time.next();
            float yl = d[0].read(t), yr = d[1].read(t);
            float fl = tone[0].process(yl), fr = tone[1].process(yr);
            if (pp) {
                float mono = (L[i] + R[i]) * 0.5f;
                d[0].push(mono + fr * fb);
                d[1].push(fl * fb);
            } else {
                d[0].push(L[i] + fl * fb);
                d[1].push(R[i] + fr * fb);
            }
            L[i] += yl * mix;
            R[i] += yr * mix;
        }
    }
};

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar Delay", "Fx|Delay", { 0xB1FBB779, 0xC12A41D8, 0xB9643CDB, 0xCB35BA70 }, false, false, "",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::params::delay(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::plugins::DelayEffect()); } } })
