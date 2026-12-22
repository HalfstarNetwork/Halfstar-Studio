// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Drum Bus — VST3 plugin built with the Halfstar Plugin Kit.
//
// All that is done to a group of drums, in one place: their attack, what holds them together, a
// distortion for the body and another for the top, and a low note that the kick sets ringing. The
// note is the one the kick ends on, listened to while it dies.
#include "halfstar/kit/Dsp.h"
#include "halfstar/kit/Vst3Plugin.h"

#include <array>
#include <cmath>

namespace halfstar::plugins {

using namespace halfstar::dsp;

namespace BusP { enum { Weight, Follow, Note, Length, Snap, Drive, Crunch, Damp, Glue, Output, Mix, Count }; }

static const kit::ParamTable& table() {
    using namespace kit;
    static const ParamTable t = {
        P("Weight", 0, 1, 0.3f, Kind::Linear, "%", "Low"),
        B("Tuned to the kick", true, "Low"),
        P("Low note", 23, 47, 33, Kind::Int, "key", "Low"),
        P("Length", 0.1f, 3, 0.7f, Kind::Log, "s", "Low"),
        P("Snap", -1, 1, 0.15f, Kind::Linear, "%", "Body"),
        P("Drive", 0, 1, 0.2f, Kind::Linear, "%", "Body"),
        P("Crunch", 0, 1, 0, Kind::Linear, "%", "Body"),
        P("Damp", 1000, 20000, 20000, Kind::Log, "Hz", "Body"),
        P("Glue", 0, 1, 0.3f, Kind::Linear, "%", "Body"),
        P("Output", -24, 12, 0, Kind::Linear, "dB", "Output"),
        P("Mix", 0, 1, 1, Kind::Linear, "%", "Output"),
    };
    return t;
}

class DrumBus : public kit::Processor {
    float sr = 48000;
    std::array<Biquad, 2> under;            // what the kick is made of
    Biquad edge, softer, clean;
    float fast = 0, slow = 0;     // the attacks
    float held = 0, less = 0;               // the glue, in decibels
    // The low note
    float re = 0, im = 0, deep = 0, rest = 0, peak = 0, before = 0, hertz = 0, swell = 0, noted = 0, ahead = 1, aside = 0;
    int since = 0, crossed = -1, turns = 0;
    double spent = 0;
    Smoothed mix, gain, weight, hot, bite;
    float damp = 0;
    bool first = true;

public:
    void prepare(float s) override {
        sr = s;
        under[0].set(Biquad::LowPass, sr, 110, 0.5412f);
        under[1].set(Biquad::LowPass, sr, 110, 1.3066f);
        edge.set(Biquad::HighPass, sr, 1800, 0.7071f);
        clean.set(Biquad::HighPass, sr, 15, 0.7071f);
        for (Smoothed* x : { &mix, &gain, &weight, &hot, &bite }) x->setTime(sr);
        reset();
    }
    void reset() override {
        for (auto& f : under) f.reset();
        for (Biquad* f : { &edge, &softer, &clean }) f->reset();
        fast = slow = held = less = re = im = deep = rest = peak = before = hertz = swell = damp = 0;
        since = int(sr);
        crossed = -1;
        turns = 0;
        spent = 0;
        first = true;
    }
    float meter() const override { return less; }
    void process(float* L, float* R, int n, const float* p, const kit::ProcessContext&, const kit::NoteEvent*, int) override {
        using namespace BusP;
        const NoDenormals quickly;
        mix.target = p[Mix];
        gain.target = dbToGain(p[Output]);
        weight.target = p[Weight];
        hot.target = p[Drive];
        bite.target = p[Crunch];
        if (first) for (Smoothed* x : { &mix, &gain, &weight, &hot, &bite }) x->reset(x->target);
        first = false;
        if (p[Damp] != damp) softer.set(Biquad::LowPass, sr, damp = p[Damp], 0.7071f);
        const auto per = [&](float seconds) { return 1 - std::exp(-1 / (seconds * sr)); };
        const float up = per(0.0006f), down = per(0.035f), lag = per(0.02f);
        const float grab = per(0.012f), loose = per(0.14f), low = per(0.004f), lower = per(0.12f), swells = per(0.015f), step = std::exp(-1 / (0.03f * sr));
        const float ring = std::exp(-6.9f / (p[Length] * sr)), quiet = std::exp(-1 / (0.012f * sr));
        const float line = -6 - 26 * p[Glue], back = -line * p[Glue] * 0.33f;
        for (int i = 0; i < n; ++i) {
            const float inL = L[i], inR = R[i], mid = 0.5f * (inL + inR), size = std::max(std::abs(inL), std::abs(inR));
            // The attack, or what comes after it
            fast += (size - fast) * (size > fast ? up : down);
            slow += (fast - slow) * lag;
            const float sudden = std::clamp((fast - slow) / (fast + 1e-5f), 0.f, 1.f);
            const float snap = std::exp2(p[Snap] * (p[Snap] > 0 ? 2.2f * sudden - 0.15f : 3.f * sudden));
            float a = inL * snap, b = inR * snap;
            // The glue: a compressor that lets the attacks go through
            const float loud = std::max(std::abs(a), std::abs(b));
            held = std::max(loud, held * (1 - down));
            const float over = p[Glue] > 0 ? std::max(0.f, gainToDb(held) - line) * 0.62f * std::min(1.f, p[Glue] * 2) : 0.f;
            less += (over - less) * (over > less ? grab : loose);
            const float hold = dbToGain(back - less);
            a *= hold;
            b *= hold;
            // The body bends, the top breaks
            const float h = hot.next(), k = 1 + h * h * 11, c = bite.next();
            if (h > 0.0001f) {
                const float even = 0.18f * h, off = std::tanh(even), lift = std::pow(k, -0.55f);
                a += (lift * (std::tanh(a * k + even) - off) - a) * std::min(1.f, h * 4);
                b += (lift * (std::tanh(b * k + even) - off) - b) * std::min(1.f, h * 4);
            }
            const float topL = edge.process(a, 0), topR = edge.process(b, 1);
            if (c > 0.0001f) {
                const float much = 4 + 30 * c;
                const auto breaks = [&](float x) { x *= much; return x / (1 + std::abs(x)); };
                a += 0.35f * c * breaks(topL);
                b += 0.35f * c * breaks(topR);
            }
            if (damp < 19900) { a = softer.process(a, 0); b = softer.process(b, 1); }

            // The low note: the first moment of each kick sets it ringing
            const float x = under[1].process(under[0].process(mid)), v = std::abs(x);
            deep += (v - deep) * (v > deep ? low : lag);
            rest += (deep - rest) * lower;
            ++since;
            if (deep > rest * 1.7f && deep > 0.012f && since > int(sr * 0.09f)) {
                since = 0;
                peak = 0;
                crossed = -1;
                turns = 0;
                spent = 0;
            }
            peak = std::max(peak, v);
            // While it dies: how long a turn takes
            if (before < 0 && x >= 0 && since > int(sr * 0.08f) && since < int(sr * 0.5f)) {
                if (crossed >= 0 && deep > peak * 0.06f) {
                    const double turn = double(since - crossed) / double(sr);
                    if (turn > 1 / 95.0 && turn < 1 / 28.0) {
                        // the last turns count the most: the note falls until its end
                        spent = turns ? spent + (turn - spent) * 0.4 : turn;
                        if (++turns >= 3) hertz = float(1 / spent);
                    }
                }
                crossed = since;
            }
            before = x;
            const float note = p[Follow] >= 0.5f && hertz > 0 ? hertz : midiToHz(p[Note]), w = TWO_PI * note / sr;
            // As long as the kick is heard the note keeps step with it, then it goes on alone
            const bool heard = since < int(sr * 0.05f) || deep > peak * 0.05f;
            const float struck = heard ? 1.f : 0.f, keep = since < int(sr * 0.004f) ? quiet : heard ? step : 1.f;
            const float cs = 1 - 0.5f * w * w, sn = w, even = 1 / std::sqrt(cs * cs + sn * sn) * keep;
            const float next = (re * cs - im * sn) * even + x * struck;
            im = (re * sn + im * cs) * even;
            re = next;
            // It gives the moment, the kick gives the level. The filter was late: that is given back
            if (note != noted) {
                noted = note;
                const float r = note / 110, lateBy = std::atan2(r / 0.5412f, 1 - r * r) + std::atan2(r / 1.3066f, 1 - r * r);
                ahead = std::cos(lateBy);
                aside = std::sin(lateBy);
            }
            const float whole = std::sqrt(re * re + im * im);
            if (since < int(sr * 0.004f)) swell *= quiet;
            else if (since < int(sr * 0.06f)) swell += (peak - swell) * swells;
            else swell *= ring;
            const float sub = weight.next() * std::min(1.f, swell) * (re * ahead - im * aside) / (whole + 1e-4f);

            const float g = gain.next(), m = mix.next();
            L[i] = inL * (1 - m) + clean.process(a + sub, 0) * g * m;
            R[i] = inR * (1 - m) + clean.process(b + sub, 1) * g * m;
        }
    }
};

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar Drum Bus", "Fx|Dynamics", { 0x7A13F9C6, 0xD50E4B82, 0xA3C76E1F, 0x489B20D5 }, false, false, "Glue",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::plugins::table(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::plugins::DrumBus()); } } })
