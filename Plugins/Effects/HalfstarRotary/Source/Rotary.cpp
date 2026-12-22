// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Rotary — VST3 plugin built with the Halfstar Plugin Kit.
//
// The speaker of an organ: a horn for the high notes and a drum for the low ones turn in a cabinet, in
// front of two microphones. What turns comes closer and goes away: its pitch, its level and its
// brightness follow. The horn is light and the drum is heavy: they do not speed up together.
#include "halfstar/kit/Dsp.h"
#include "halfstar/kit/Vst3Plugin.h"

#include <array>
#include <cmath>

namespace halfstar::plugins {

using namespace halfstar::dsp;

namespace RotaryP { enum { Speed, Slow, Fast, Inertia, Drive, Horn, Closeness, Width, Output, Mix, Count }; }

static const kit::ParamTable& table() {
    using namespace kit;
    static const ParamTable t = {
        C("Speed", { "Stopped", "Slow", "Fast" }, 1, "Rotor"),
        P("Slow", 0.1f, 3, 0.8f, Kind::Log, "Hz", "Rotor"),
        P("Fast", 3, 12, 6.7f, Kind::Log, "Hz", "Rotor"),
        P("Weight", 0, 1, 0.5f, Kind::Linear, "%", "Rotor"),
        P("Drive", 0, 1, 0.2f, Kind::Linear, "%", "Cabinet"),
        P("Horn", 0, 1, 0.5f, Kind::Linear, "%", "Cabinet"),
        P("Closeness", 0, 1, 0.6f, Kind::Linear, "%", "Cabinet"),
        P("Width", 0, 1, 0.8f, Kind::Linear, "%", "Cabinet"),
        P("Output", -24, 12, 0, Kind::Linear, "dB", "Output"),
        P("Mix", 0, 1, 1, Kind::Linear, "%", "Output"),
    };
    return t;
}

class Rotary : public kit::Processor {
    struct Rotor { float turns = 0, speed = 0; DelayLine line; std::array<float, 2> shade {}; };
    float sr = 48000;
    Rotor horn, drum;
    std::array<Biquad, 2> low, high;
    Biquad deep;
    float bias = 0;
    Smoothed mix, gain, push, tilt, close;
    bool first = true;

    // Towards the speed that is asked, as fast as its weight lets it
    void spin(Rotor& r, float wanted, float up, float down) const {
        r.speed += (wanted - r.speed) * (wanted > r.speed ? up : down);
        r.turns += r.speed / sr;
        r.turns -= std::floor(r.turns);
    }

public:
    void prepare(float s) override {
        sr = s;
        horn.line.resize(int(sr * 0.012f));
        drum.line.resize(int(sr * 0.012f));
        for (auto& f : low) f.set(Biquad::LowPass, sr, 800, 0.7071f);
        for (auto& f : high) f.set(Biquad::HighPass, sr, 800, 0.7071f);
        deep.set(Biquad::HighPass, sr, 20, 0.7071f);
        for (Smoothed* x : { &mix, &gain, &push, &tilt, &close }) x->setTime(sr, 0.03f);
        reset();
    }
    void reset() override {
        for (Rotor* r : { &horn, &drum }) { r->turns = 0; r->line.clear(); r->shade.fill(0); }
        for (auto& f : low) f.reset();
        for (auto& f : high) f.reset();
        deep.reset();
        first = true;
    }
    void process(float* L, float* R, int n, const float* p, const kit::ProcessContext&, const kit::NoteEvent*, int) override {
        using namespace RotaryP;
        const NoDenormals quick;
        const int gear = std::clamp(int(p[Speed] + 0.5f), 0, 2);
        const float turn = gear == 2 ? p[Fast] : gear == 1 ? p[Slow] : 0.f;
        mix.target = p[Mix];
        gain.target = dbToGain(p[Output]);
        push.target = 1 + p[Drive] * p[Drive] * 14;
        tilt.target = p[Horn];
        close.target = p[Closeness];
        if (first) {
            for (Smoothed* x : { &mix, &gain, &push, &tilt, &close }) x->reset(x->target);
            horn.speed = turn;
            drum.speed = turn * 0.85f;
            first = false;
        }
        // Seconds to get most of the way, for a middling weight: the drum takes four times as long
        const float heavy = std::exp2((p[Inertia] - 0.5f) * 5);
        const auto rate = [&](float seconds) { return 1 - std::exp(-1 / (seconds * heavy * sr)); };
        const float hornUp = rate(0.35f), hornDown = rate(0.55f), drumUp = rate(1.4f), drumDown = rate(1.1f);
        const float apart = p[Width] * 0.25f, ms = sr * 0.001f;     // a quarter of a turn each side: they face each other
        for (int i = 0; i < n; ++i) {
            const float in = deep.process(0.5f * (L[i] + R[i]));
            spin(horn, turn, hornUp, hornDown);
            spin(drum, turn * 0.85f, drumUp, drumDown);
            // The tubes: one side bends before the other
            const float k = push.next(), hot = in * k, lean = 0.15f * std::min(1.f, k - 1);
            const float tube = k > 1.001f ? (std::tanh(hot + lean) - std::tanh(lean)) / std::pow(k, 0.45f) : in;
            horn.line.push(high[1].process(high[0].process(tube)));
            drum.line.push(low[1].process(low[0].process(tube)));
            const float t = tilt.next(), near = close.next();
            const float highs = std::min(1.f, 2 * t), lows = std::min(1.f, 2 - 2 * t);
            std::array<float, 2> out {};
            for (int side = 0; side < 2; ++side) {
                const float where = side ? apart : -apart;
                // 1 when the mouth of the horn faces the microphone, -1 when it turns its back to it
                const float face = fastSine(horn.turns + where + 0.25f), belly = fastSine(0.75f - drum.turns + where);
                const float a = horn.line.read((1.2f - 0.55f * face) * ms);      // 19 cm of radius
                // Behind the horn the high notes are lost
                float& shade = horn.shade[size_t(side)];
                shade += (a - shade) * std::clamp(0.62f + 0.38f * face, 0.05f, 1.f);
                // The wood of the cabinet sends some of it back, later
                const float wood = 0.22f * horn.line.read((3.1f + 0.4f * fastSine(horn.turns + where + 0.6f)) * ms) + 0.14f * horn.line.read((5.3f - 0.3f * fastSine(horn.turns - where)) * ms);
                const float b = drum.line.read((1.2f - 0.15f * belly) * ms);
                const float level = 1 + (0.25f + 0.45f * near) * face - 0.15f * near;
                out[size_t(side)] = highs * (shade * level + wood) + lows * b * (1 + (0.1f + 0.3f * near) * belly);
            }
            const float g = gain.next(), m = mix.next();
            L[i] = L[i] * (1 - m) + out[0] * g * m;
            R[i] = R[i] * (1 - m) + out[1] * g * m;
        }
    }
};

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar Rotary", "Fx|Modulation", { 0x5C92E7A1, 0x40BD63F8, 0x97E1A05C, 0xD83B2F46 }, false, false, "",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::plugins::table(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::plugins::Rotary()); } } })
