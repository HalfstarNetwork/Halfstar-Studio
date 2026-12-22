// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Vinyl — VST3 plugin built with the Halfstar Plugin Kit.
//
// An old record on an old turntable. The hole is never quite in the middle, so the pitch goes round
// with the record; the groove is worn, so the highs and the lows are gone; dust clicks, and the
// surface is heard under the music. The motor can be stopped by hand.
#include "halfstar/kit/Dsp.h"
#include "halfstar/kit/Vst3Plugin.h"

#include <array>
#include <cmath>

namespace halfstar::plugins {

using namespace halfstar::dsp;

namespace VinylP { enum { Dust, Surface, Wear, Width, Speed, Warp, Unsteady, Motor, Stop, Mix, Count }; }

static const kit::ParamTable& table() {
    using namespace kit;
    static const ParamTable t = {
        P("Dust", 0, 1, 0.3f, Kind::Linear, "%", "Record"),
        P("Surface", 0, 1, 0.25f, Kind::Linear, "%", "Record"),
        P("Wear", 0, 1, 0.35f, Kind::Linear, "%", "Record"),
        P("Width", 0, 1, 0.7f, Kind::Linear, "%", "Record"),
        C("Speed", { "33", "45", "78" }, 0, "Turntable"),
        P("Warp", 0, 1, 0.25f, Kind::Linear, "%", "Turntable"),
        P("Unsteady", 0, 1, 0.15f, Kind::Linear, "%", "Turntable"),
        B("Motor", true, "Turntable"),
        P("Stop time", 0.1f, 4, 0.8f, Kind::Log, "s", "Turntable"),
        P("Mix", 0, 1, 1, Kind::Linear, "%", "Turntable"),
    };
    return t;
}

class Vinyl : public kit::Processor {
    static constexpr float LONGEST_STOP = 4.f;
    float sr = 48000;
    std::array<DelayLine, 2> groove;
    int late = 240;                 // samples: the pitch moves around this delay
    // The arm on the record
    std::array<Biquad, 2> high, low;
    float worn = -1;
    // The motor
    double turn = 0;                // of the record, 0..1
    float speed = 1, lag = 0;       // 1 at its speed; samples it is late since it slowed down
    float back = 1;                 // 0..1 after a stop: from the late sound to the one of now
    Smoothed drift, drifts, width, mix, warp, unsteady, surface;
    // What is on it
    Rng dust, hiss;
    struct Click { Biquad ring; float level = 0, side = 0, fall = 0; };
    std::array<Click, 4> clicks;
    int nextClick = 0;
    std::array<float, 2> pink {};
    float heard = 0;                // the noise is only there while the song plays
    bool first = true;

public:
    void prepare(float s) override {
        sr = s;
        late = int(sr * 0.006f);
        for (auto& g : groove) g.resize(int(sr * (LONGEST_STOP * 1.1f + 0.05f)));
        for (Smoothed* x : { &width, &mix, &warp, &unsteady, &surface }) x->setTime(sr);
        drift.setTime(sr, 0.05f);
        drifts.setTime(sr, 0.02f);
        reset();
    }
    void reset() override {
        for (auto& g : groove) g.clear();
        for (auto& f : high) f.reset();
        for (auto& f : low) f.reset();
        worn = -1;
        turn = 0;
        speed = back = 1;
        lag = heard = 0;
        drift.reset(0);
        drifts.reset(0);
        dust = {};
        hiss = { 0x9E3779B9u };
        for (Click& c : clicks) c = {};
        nextClick = 0;
        pink = {};
        first = true;
    }
    int latency() const override { return late; }

    void process(float* L, float* R, int n, const float* p, const kit::ProcessContext& ctx, const kit::NoteEvent*, int) override {
        using namespace VinylP;
        const NoDenormals quickly;
        width.target = p[Width];
        mix.target = p[Mix];
        warp.target = p[Warp];
        unsteady.target = p[Unsteady];
        surface.target = p[Surface];
        if (first) for (Smoothed* x : { &width, &mix, &warp, &unsteady, &surface }) x->reset(x->target);
        first = false;
        if (p[Wear] != worn) {
            worn = p[Wear];
            for (auto& f : high) f.set(Biquad::LowPass, sr, 17000 * std::pow(0.2f, worn), 0.7071f);
            for (auto& f : low) f.set(Biquad::HighPass, sr, 20 * std::pow(9.f, worn), 0.7071f);
        }
        static constexpr double turnsPerMinute[] = { 100 / 3.0, 45, 78 };
        const double perSample = turnsPerMinute[std::clamp(int(p[Speed]), 0, 2)] / 60 / double(sr);
        const bool runs = p[Motor] >= 0.5f;
        const float gives = 1 / (p[Stop] * sr), starts = 1 / (std::min(p[Stop], 0.6f) * sr), melts = 1 / (0.02f * sr);
        const float small = 22 * p[Dust] * p[Dust] / sr, big = 1.6f * p[Dust] / sr, comes = 1 / (0.15f * sr);
        // How far the needle goes from its place, so that the pitch moves as much at each speed (1.2 % at most)
        const float reach = std::min(float(late) * 0.7f, float(0.012 / (TWO_PI * perSample)));
        for (int i = 0; i < n; ++i) {
            groove[0].push(L[i]);
            groove[1].push(R[i]);
            const float dryL = groove[0].read(float(late) + 1), dryR = groove[1].read(float(late) + 1);

            // The motor: when it stops the record falls behind; when it starts again it is late, then joins the song
            if (runs && speed < 1) speed = std::min(1.f, speed + starts);
            else if (!runs && speed > 0) speed = std::max(0.f, speed - gives);
            if (speed < 1) {
                if (speed <= 0 && !runs) lag = 0;       // silent: the next start begins with what is played then
                else lag = std::min(lag + 1 - speed, float(groove[0].buf.size()) - float(2 * late) - 8);
                back = 0;
            } else if (back < 1) {
                back = std::min(1.f, back + melts);
                if (back >= 1) lag = 0;
            }
            turn += perSample * double(speed);
            turn -= std::floor(turn);

            // Around in circles, and a little by itself
            if ((i & 31) == 0) drift.target = hiss.next();
            const float circle = fastSine(float(turn)) + 0.25f * fastSine(2 * float(turn) + 0.16f);
            drifts.target = drift.next() * 6;
            const float off = warp.next() * reach * 0.8f * circle + unsteady.next() * float(late) * 0.25f * std::clamp(drifts.next(), -1.f, 1.f);
            const float place = float(late) + 1 + std::clamp(off, -0.95f * float(late), 0.95f * float(late));
            float a = groove[0].read(place + lag), b = groove[1].read(place + lag);
            if (back < 1 && speed >= 1) {
                a += (groove[0].read(place) - a) * back;
                b += (groove[1].read(place) - b) * back;
            }
            const float strength = std::min(1.f, speed * 5);      // a slow record is hardly heard
            a *= strength;
            b *= strength;

            // The groove
            if (worn > 0) {
                a = low[0].process(high[0].process(a, 0), 0);
                b = low[1].process(high[1].process(b, 0), 0);
            }
            const float mid = 0.5f * (a + b), side = 0.5f * (a - b) * width.next();
            a = mid + side;
            b = mid - side;

            // The dust and the surface
            heard += ((ctx.playing ? strength : 0.f) - heard) * comes;
            float noiseL = 0, noiseR = 0;
            const float chance = 0.5f * (dust.next() + 1);
            if (chance < (small + big) * speed) {
                Click& c = clicks[size_t(nextClick)];
                nextClick = (nextClick + 1) % int(clicks.size());
                const bool pop = chance < big * speed;
                const float size = 0.5f * (dust.next() + 1);
                c.ring.set(Biquad::BandPass, sr, pop ? 500 + 700 * size : 1800 + 4200 * size, pop ? 0.8f : 1.4f);
                c.ring.reset();
                c.level = (pop ? 0.5f : 0.16f) * (0.15f + size * size);
                c.side = 0.7f * dust.next();
                c.fall = std::exp(-1 / ((pop ? 0.0012f : 0.0003f) * sr));
            }
            for (Click& c : clicks) {
                if (c.level <= 0) continue;
                const float x = c.ring.process(c.level);
                c.level *= c.fall;
                if (c.level < 1e-6f && std::abs(x) < 1e-6f) { c.level = 0; continue; }
                noiseL += x * (1 - std::max(0.f, c.side));
                noiseR += x * (1 + std::min(0.f, c.side));
            }
            const float dirt = surface.next();
            if (dirt > 0.0001f) {
                const float level = 0.03f * dirt * dirt * (1 + 0.35f * fastSine(float(turn) + 0.32f));     // louder on one side of the record
                for (size_t c = 0; c < 2; ++c) {
                    const float white = hiss.next();
                    pink[c] += (white - pink[c]) * 0.12f;
                    (c ? noiseR : noiseL) += level * (pink[c] * 1.8f + white * 0.2f);
                }
            }
            const float m = mix.next();
            L[i] = dryL + (a + noiseL * heard - dryL) * m;
            R[i] = dryR + (b + noiseR * heard - dryR) * m;
        }
    }
};

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar Vinyl", "Fx|Distortion", { 0x0EE28E2A, 0x4314C3C5, 0x33BEE7DC, 0x63E4B111 }, false, false, "",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::plugins::table(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::plugins::Vinyl()); } } })
