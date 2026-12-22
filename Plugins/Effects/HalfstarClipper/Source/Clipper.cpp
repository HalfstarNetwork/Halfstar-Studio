// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Clipper — VST3 plugin built with the Halfstar Plugin Kit.
//
// Everything above the ceiling is cut, at once: a limiter turns the sound down around a peak, a
// clipper only removes the peak. The corners it makes are full of high frequencies that do not fit
// in the file and would come back as false notes, so it works on four times more samples.
//
// Without these high frequencies the peaks are a little higher again. What is still above the ceiling
// is turned down for a moment, smoothly, instead of being cut a second time.
//
// Only what is taken away goes through the filters. A sound that stays under the ceiling comes out
// as it came in, to the last bit.
#include "halfstar/kit/Dsp.h"
#include "halfstar/kit/Vst3Plugin.h"

#include <array>
#include <cmath>

namespace halfstar::plugins {

using namespace halfstar::dsp;

namespace ClipP { enum { Drive, Ceiling, Softness, Mix, Cut, Count }; }

static const kit::ParamTable& table() {
    using namespace kit;
    static const ParamTable t = {
        P("Drive", 0, 24, 0, Kind::Linear, "dB"),
        P("Ceiling", -24, 0, -0.3f, Kind::Linear, "dB"),
        P("Softness", 0, 1, 0.25f, Kind::Linear, "%"),
        P("Mix", 0, 1, 1, Kind::Linear, "%"),
        B("Cut only", false),
    };
    return t;
}

namespace {

constexpr int TIMES = 4;                    // more samples
constexpr int TAPS = 32;                    // of the sound, on each side of the filters together
constexpr int LENGTH = TIMES * TAPS + 1;    // odd: its middle is a sample
constexpr int LATE = TAPS;                  // samples: half of the filter on the way in, half on the way out
constexpr int AHEAD = 32;                   // samples: how early the sound is turned down before what is still too loud
constexpr int KEPT = LENGTH + TIMES - 1;    // the newest of the four is three steps after a sample

// A low-pass at the top of what the file can hold (a sinc in a Kaiser window)
const std::array<float, LENGTH>& lowPass() {
    static const std::array<float, LENGTH> filter = [] {
        const auto bessel = [](double x) {
            double sum = 1, term = 1;
            for (int k = 1; k < 40; ++k) { term *= (x / (2 * k)) * (x / (2 * k)); sum += term; }
            return sum;
        };
        std::array<float, LENGTH> h {};
        std::array<double, LENGTH> exact {};
        const double pi = 3.14159265358979323846, cut = 0.98 / TIMES, beta = 8;
        const int middle = LENGTH / 2;
        double sum = 0;
        for (int i = 0; i < LENGTH; ++i) {
            const double x = i - middle, side = x / middle;
            const double sinc = x == 0 ? cut : std::sin(pi * cut * x) / (pi * x);
            sum += exact[size_t(i)] = sinc * bessel(beta * std::sqrt(1 - side * side)) / bessel(beta);
        }
        for (int i = 0; i < LENGTH; ++i) h[size_t(i)] = float(exact[size_t(i)] / sum);
        return h;
    }();
    return filter;
}

// The same, for each of the samples that are put between two others
const std::array<std::array<float, TAPS>, TIMES>& between() {
    static const auto steps = [] {
        std::array<std::array<float, TAPS>, TIMES> all {};
        for (int k = 0; k < TIMES; ++k) for (int j = 0; j < TAPS; ++j) all[size_t(k)][size_t(j)] = lowPass()[size_t(j * TIMES + k)] * float(TIMES);
        return all;
    }();
    return steps;
}

// Eight sums side by side, which the processor does together
float filtered(const float* x, const float* h, int n) {
    std::array<float, 8> sums {};
    int j = 0;
    for (; j + 8 <= n; j += 8) for (size_t k = 0; k < 8; ++k) sums[k] += x[size_t(j) + k] * h[size_t(j) + k];
    float sum = 0;
    for (const float s : sums) sum += s;
    for (; j < n; ++j) sum += x[j] * h[j];
    return sum;
}

// The last samples, always in a row: each one is written twice
template <int N> struct History {
    std::array<float, size_t(2 * N)> data {};
    int at = 0;
    void push(float x) {
        at = (at + N - 1) % N;
        data[size_t(at)] = data[size_t(at + N)] = x;
    }
    const float* newest() const { return data.data() + at; }    // then the older ones
    void clear(float to = 0.f) { data.fill(to); }
};

// Turns the sound down around the moments that are above the ceiling. The gain is the lowest one that
// the next samples need, averaged over as many: it is there in time, and never moves suddenly
class Hold {
    History<AHEAD + 1> m_sound;
    History<AHEAD + 1> m_needed, m_lowest;
    int m_calm = 2 * AHEAD + 2;     // samples since the last one that was too loud
public:
    void clear() { m_sound.clear(); m_needed.clear(1.f); m_lowest.clear(1.f); m_calm = 2 * AHEAD + 2; }
    // Gives back what came in AHEAD samples before
    float next(float x, float top) {
        const float size = std::abs(x);
        m_calm = size > top ? 0 : m_calm + (m_calm < 2 * AHEAD + 2);
        m_sound.push(x);
        m_needed.push(size > top ? top / size : 1.f);
        const float then = m_sound.newest()[AHEAD];
        if (m_calm >= 2 * AHEAD + 2) { m_lowest.push(1.f); return then; }
        m_lowest.push(*std::min_element(m_needed.newest(), m_needed.newest() + AHEAD + 1));
        float sum = 0;
        for (int i = 0; i <= AHEAD; ++i) sum += m_lowest.newest()[i];
        return std::clamp(then * sum / float(AHEAD + 1), -top, top);
    }
};

} // namespace

class Clipper : public kit::Processor {
    struct Side {
        History<TAPS + 1> in;
        History<KEPT> cut;          // what was taken away, four times per sample
        int silent = KEPT;          // how long ago
        Hold hold;
        History<AHEAD + 1> plain;   // the sound as it came in, that waits with the other one
        void clear() { in.clear(); cut.clear(); silent = KEPT; hold.clear(); plain.clear(); }
    };
    std::array<Side, 2> sides;
    Smoothed drive, ceiling, softness, mix;
    float sr = 48000, shown = 0;
    bool first = true;

    // What the sound becomes: straight up to the knee, then bent towards the ceiling (1)
    static float bend(float size, float knee) {
        if (size <= knee) return size;
        if (knee > 0.999f) return 1.f;
        return knee + (1 - knee) * std::tanh((size - knee) / (1 - knee));
    }

public:
    void prepare(float s) override {
        sr = s;
        between();                  // made here, never while the sound plays
        for (Smoothed* x : { &drive, &ceiling, &softness, &mix }) x->setTime(sr, 0.01f);
        reset();
    }
    void reset() override {
        for (Side& s : sides) s.clear();
        shown = 0;
        first = true;
    }
    int latency() const override { return LATE + AHEAD; }
    float meter() const override { return shown; }

    void process(float* L, float* R, int n, const float* p, const kit::ProcessContext&, const kit::NoteEvent*, int) override {
        using namespace ClipP;
        const NoDenormals quickly;
        const auto& h = lowPass();
        const auto& steps = between();
        drive.target = dbToGain(p[Drive]);
        ceiling.target = dbToGain(p[Ceiling]);
        softness.target = p[Softness];
        mix.target = p[Mix];
        if (first) for (Smoothed* x : { &drive, &ceiling, &softness, &mix }) x->reset(x->target);
        first = false;
        const bool onlyCut = p[Cut] >= 0.5f;
        float most = 1;
        float* const out[2] = { L, R };
        for (int i = 0; i < n; ++i) {
            const float up = drive.next(), top = ceiling.next(), knee = 1 - 0.75f * softness.next(), m = mix.next();
            for (size_t c = 0; c < 2; ++c) {
                Side& s = sides[c];
                s.in.push(out[c][i] * up);
                const float* x = s.in.newest();
                for (int k = 0; k < TIMES; ++k) {
                    // The first of the four is a sample that is already there
                    const float v = k == 0 ? x[TAPS / 2] : filtered(x, steps[size_t(k)].data(), TAPS);
                    const float size = std::abs(v) / top, kept = bend(size, knee);
                    if (kept < size) {
                        most = std::max(most, size / kept);
                        s.silent = 0;
                    } else if (s.silent < KEPT) ++s.silent;
                    s.cut.push(std::copysign((size - kept) * top, v));
                }
                const float now = x[LATE];
                const float left = s.hold.next(s.silent < KEPT ? now - filtered(s.cut.newest() + TIMES - 1, h.data(), LENGTH) : now, top);
                s.plain.push(now);
                const float plain = s.plain.newest()[AHEAD], gone = plain - left;
                out[c][i] = onlyCut ? gone : plain - gone * m;
            }
        }
        // Decibels, falling slowly enough to be seen
        shown = std::max(gainToDb(most), shown * std::exp(-float(n) / (0.12f * sr)));
        if (shown < 0.01f) shown = 0;
    }
};

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar Clipper", "Fx|Dynamics|Distortion", { 0x3E91C7A4, 0x68B24F0D, 0x95D13E7B, 0xC2084AF6 }, false, false, "Gain reduction",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::plugins::table(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::plugins::Clipper()); } } })
