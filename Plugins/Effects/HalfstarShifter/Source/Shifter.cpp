// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Shifter — VST3 plugin built with the Halfstar Plugin Kit.
//
// Every frequency is moved by the same number of hertz: a note is no longer in tune with itself, and
// turns into a bell. By less than a hertz it swirls without an end. The sound is split in two halves a
// quarter of a turn apart (all-pass filters by Olli Niemitalo), each multiplied by a wave: added they
// go up, subtracted they go down, and one alone goes both ways at once: a ring modulator.
#include "halfstar/kit/Dsp.h"
#include "halfstar/kit/Vst3Plugin.h"

#include <array>
#include <cmath>

namespace halfstar::plugins {

using namespace halfstar::dsp;

namespace ShifterP { enum { Way, Shift, Time, Feedback, Tone, Output, Mix, Count }; }

static const kit::ParamTable& table() {
    using namespace kit;
    static const ParamTable t = {
        C("Way", { "Up", "Down", "Up left, down right", "Both at once" }, 0, "Shift"),
        P("Shift", 0.05f, 4000, 4, Kind::Log, "Hz", "Shift"),
        P("Time", 1, 1000, 120, Kind::Log, "ms", "Repeats"),
        P("Feedback", 0, 0.95f, 0, Kind::Linear, "%", "Repeats"),
        P("Tone", 500, 20000, 12000, Kind::Log, "Hz", "Repeats"),
        P("Output", -24, 12, 0, Kind::Linear, "dB", "Output"),
        P("Mix", 0, 1, 1, Kind::Linear, "%", "Output"),
    };
    return t;
}

// The same sound twice, a quarter of a turn apart at every frequency that is heard
struct Quarter {
    struct Step {
        float x1 = 0, x2 = 0, y1 = 0, y2 = 0;
        float process(float x, float a) { const float y = a * (x + y2) - x2; x2 = x1; x1 = x; y2 = y1; y1 = y; return y; }
    };
    std::array<Step, 4> a, b;
    float before = 0;
    void process(float x, float& still, float& turned) {
        static constexpr std::array<double, 4> A { 0.6923878, 0.9360654322959, 0.9882295226860, 0.9987488452737 }, B { 0.4021921162426, 0.8561710882420, 0.9722909545651, 0.9952884791278 };
        float u = x, v = x;
        for (size_t i = 0; i < 4; ++i) { u = a[i].process(u, float(A[i] * A[i])); v = b[i].process(v, float(B[i] * B[i])); }
        still = before;
        before = u;
        turned = v;
    }
};

class Shifter : public kit::Processor {
    float sr = 48000;
    std::array<Quarter, 2> halves;
    std::array<DelayLine, 2> line;
    std::array<float, 2> soft {}, back {};
    double turns = 0;
    Smoothed mix, gain, hertz, late, again;
    std::array<Smoothed, 2> up;         // 1 up, -1 down, 0 both
    Biquad deep;
    bool first = true;

public:
    void prepare(float s) override {
        sr = s;
        for (auto& l : line) l.resize(int(sr * 1.05f) + 8);
        deep.set(Biquad::HighPass, sr, 18, 0.7071f);
        for (Smoothed* x : { &mix, &gain, &again, &up[0], &up[1] }) x->setTime(sr, 0.02f);
        hertz.setTime(sr, 0.03f);
        late.setTime(sr, 0.15f);
        reset();
    }
    void reset() override {
        halves = {};
        for (auto& l : line) l.clear();
        soft.fill(0);
        back.fill(0);
        deep.reset();
        turns = 0;
        first = true;
    }
    void process(float* L, float* R, int n, const float* p, const kit::ProcessContext&, const kit::NoteEvent*, int) override {
        using namespace ShifterP;
        const NoDenormals quick;
        const int way = std::clamp(int(p[Way] + 0.5f), 0, 3);
        mix.target = p[Mix];
        gain.target = dbToGain(p[Output]);
        hertz.target = p[Shift];
        late.target = std::max(2.f, p[Time] * 0.001f * sr);
        again.target = p[Feedback];
        up[0].target = way == 1 ? -1.f : way == 3 ? 0.f : 1.f;
        up[1].target = way == 0 ? 1.f : way == 3 ? 0.f : -1.f;
        if (first) for (Smoothed* x : { &mix, &gain, &hertz, &late, &again, &up[0], &up[1] }) x->reset(x->target);
        first = false;
        const float dull = 1 - std::exp(-TWO_PI * std::min(p[Tone], sr * 0.45f) / sr);
        for (int i = 0; i < n; ++i) {
            turns += double(hertz.next()) / double(sr);
            turns -= std::floor(turns);
            const float s = fastSine(float(turns)), c = fastSine(float(turns) + 0.25f);
            const float m = mix.next(), g = gain.next(), f = again.next(), d = late.next();
            float* const io[2] = { L + i, R + i };
            for (size_t side = 0; side < 2; ++side) {
                const float in = *io[side];
                float still, turned;
                halves[side].process(in + back[side], still, turned);
                const float one = up[side].next(), y = (still * c + turned * s * one) * (1.4142f - 0.4142f * std::abs(one));
                line[side].push(y);
                // What comes back is moved again: each repeat is a step further
                const float r = deep.process(line[side].read(d), int(side));
                soft[side] += (r - soft[side]) * dull;
                back[side] = f > 0.0001f ? std::tanh(soft[side] * f) : 0.f;
                *io[side] = in * (1 - m) + y * g * m;
            }
        }
    }
};

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar Shifter", "Fx|Modulation", { 0xE1470B9D, 0x6A2C58F3, 0xB90D74E6, 0x25F8C31A }, false, false, "",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::plugins::table(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::plugins::Shifter()); } } })
