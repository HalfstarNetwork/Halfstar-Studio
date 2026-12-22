// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Amp — VST3 plugin built with the Halfstar Plugin Kit.
#include "halfstar/kit/Convolver.h"
#include "halfstar/kit/Dsp.h"
#include "halfstar/kit/Vst3Plugin.h"

#include <array>
#include <atomic>
#include <memory>

namespace halfstar::plugins {

using namespace halfstar::dsp;

namespace AmpP { enum { Model, Gain, Bass, Middle, Treble, Presence, Speaker, Mic, Output, Count }; }

static const kit::ParamTable& table() {
    using namespace kit;
    static const ParamTable t = {
        C("Amp", { "Clean", "Crunch", "Lead", "Bass amp" }, 1, "Amplifier"),
        P("Gain", 0, 1, 0.5f, Kind::Linear, "%", "Amplifier"),
        P("Bass", -12, 12, 0, Kind::Linear, "dB", "Tone"),
        P("Middle", -12, 12, 0, Kind::Linear, "dB", "Tone"),
        P("Treble", -12, 12, 0, Kind::Linear, "dB", "Tone"),
        P("Presence", -12, 12, 0, Kind::Linear, "dB", "Tone"),
        C("Speaker", { "Small 1x10", "Open 2x12", "Closed 4x12", "Bass 8x10", "None", "Your own" }, 1, "Speaker"),
        P("Microphone", 0, 1, 0.35f, Kind::Linear, "%", "Speaker"),
        P("Output", -24, 24, 0, Kind::Linear, "dB", "Output"),
    };
    return t;
}

// low, high: decibels before the tubes at the ends of the Gain knob; tight: what the tubes do not hear (Hz)
struct Voicing { float low, high, tight, bias; int stages; float level; };
static constexpr Voicing kVoicings[] = {
    { -6, 20, 60, 0.05f, 1, 0.75f },
    { 6, 36, 110, 0.18f, 2, 0.5f },
    { 16, 54, 160, 0.12f, 3, 0.42f },
    { -4, 30, 25, 0.15f, 2, 0.55f },
};
// thump: bump of the box; hollow: what the cone lacks; bite: its crack; top: where it stops
struct Box { float cut, thump, thumpDb, hollow, hollowDb, bite, biteDb, top; };
static constexpr Box kBoxes[] = {
    { 110, 180, 3, 500, -3, 2900, 5, 5200 },
    { 80, 125, 3, 420, -4, 2700, 5, 5000 },
    { 70, 105, 5, 450, -5, 3300, 5, 4600 },
    { 38, 75, 4, 600, -3, 1900, 3, 4200 },
};

// A tube: rounds the wave, one side before the other when it has a bias. It gives the average of
// its curve between two samples rather than the curve at each one, which leaves far less of what
// folds back ("antiderivative antialiasing", Parker, Zavalishin and Le Bivic, 2016).
class TubeCurve {
public:
    static const TubeCurve& get() { static const TubeCurve curve; return curve; }
    double tanh(double x) const {
        const double at = std::abs(x) * PER_UNIT;
        if (at >= SIZE) return x < 0 ? -1 : 1;
        const int i = int(at);
        const double y = m_tanh[size_t(i)] + (m_tanh[size_t(i + 1)] - m_tanh[size_t(i)]) * (at - i);
        return x < 0 ? -y : y;
    }
    // Integral of tanh. Between two points of the table, the cubic that has the right slope at both
    double integral(double x) const {
        x = std::abs(x);
        const double at = x * PER_UNIT;
        if (at >= SIZE) return x - 0.6931471805599453;
        const int i = int(at);
        const double t = at - i, u = 1 - t, step = 1.0 / PER_UNIT;
        return m_area[size_t(i)] * (1 + 2 * t) * u * u + m_area[size_t(i + 1)] * (3 - 2 * t) * t * t +
               step * t * u * (m_tanh[size_t(i)] * u - m_tanh[size_t(i + 1)] * t);
    }
private:
    static constexpr int PER_UNIT = 128, SIZE = 12 * PER_UNIT;
    TubeCurve() {
        for (int i = 0; i <= SIZE; ++i) {
            const double x = double(i) / PER_UNIT;
            m_tanh[size_t(i)] = std::tanh(x);
            m_area[size_t(i)] = x + std::log1p(std::exp(-2 * x)) - 0.6931471805599453;
        }
    }
    std::array<double, SIZE + 1> m_tanh {}, m_area {};
};
struct Tube {
    double was = 0, area = 0;       // the last input, and the integral of the curve there
    void reset() { was = area = 0; }
    float process(const TubeCurve& curve, float in, float bias = 0) {
        const double x = double(in) + bias, now = curve.integral(x), move = x - was;
        const double out = std::abs(move) > 1e-3 ? (now - area) / move : curve.tanh((x + was) * 0.5);
        was = x;
        area = now;
        return float(out - curve.tanh(bias));
    }
};

class Amp : public kit::Processor {
    static constexpr int OVER = 4;      // the tubes work this many times faster: less of what folds back
    struct Channel {
        std::array<Biquad, 4> up, down;
        std::array<Biquad, 3> dc;
        std::array<Biquad, 2> top;
        std::array<Tube, 3> tubes;
        Tube power;
        Biquad tight, bass, middle, treble, presence, cut, thump, hollow, bite;
        template <class F> void each(F fn) {
            for (auto& f : up) fn(f);
            for (auto& f : down) fn(f);
            for (auto& f : dc) fn(f);
            for (auto& f : top) fn(f);
            for (auto& f : tubes) fn(f);
            fn(power);
            for (Biquad* f : { &tight, &bass, &middle, &treble, &presence, &cut, &thump, &hollow, &bite }) fn(*f);
        }
    };
    // A loudspeaker of one's own: its impulse response. It comes to the audio thread through `ready`;
    // the one before goes away with the next one
    std::unique_ptr<Impulse> cab, nextCab;
    std::atomic<Impulse*> ready { nullptr }, old { nullptr };
    Convolver room;
    static constexpr float LONGEST = 0.5f;      // seconds: a loudspeaker, not a hall

    void takeCab() {
        if (nextCab && room.current() == nextCab.get()) { std::swap(cab, nextCab); old = nextCab.release(); }
        if (nextCab || old.load()) return;
        if (Impulse* i = ready.exchange(nullptr)) {
            if (cab) { nextCab.reset(i); room.change(i); }
            else { cab.reset(i); room.start(i); }
        }
    }
    const TubeCurve& curve = TubeCurve::get();
    std::array<Channel, 2> ch;
    std::array<float, AmpP::Count> last {};
    float sr = 48000;
    Smoothed drive, level;
    bool first = true;

    void tune(const float* p) {
        using namespace AmpP;
        const int speaker = int(p[Speaker]);
        for (auto& c : ch) {
            c.tight.set(Biquad::HighPass, sr, kVoicings[size_t(std::clamp(int(p[Model]), 0, 3))].tight, 0.6f);
            c.bass.set(Biquad::LowShelf, sr * OVER, 120, 0.7f, p[Bass]);
            c.middle.set(Biquad::Peak, sr * OVER, 650, 0.7f, p[Middle]);
            c.treble.set(Biquad::HighShelf, sr * OVER, 2400, 0.7f, p[Treble]);
            c.presence.set(Biquad::Peak, sr * OVER, 4200, 0.8f, p[Presence]);
            if (speaker < 0 || speaker > 3) continue;
            // Towards the edge of the cone the sound gets darker and rounder
            const Box& b = kBoxes[speaker];
            const float edge = p[Mic], top = b.top * (1.15f - 0.45f * edge);
            c.cut.set(Biquad::HighPass, sr, b.cut, 0.8f);
            c.thump.set(Biquad::Peak, sr, b.thump, 1.4f, b.thumpDb + edge);
            c.hollow.set(Biquad::Peak, sr, b.hollow, 0.8f, b.hollowDb);
            c.bite.set(Biquad::Peak, sr, b.bite, 1.1f, b.biteDb - 8 * edge);
            c.top[0].set(Biquad::LowPass, sr, top, 0.5412f);
            c.top[1].set(Biquad::LowPass, sr, top, 1.3066f);
        }
        std::copy(p, p + Count, last.begin());
    }

public:
    ~Amp() override { delete ready.load(); delete old.load(); }
    void setSound(const kit::Sound& sound) override {
        float most = 0;
        for (int i = 0; i < sound.samples; ++i) most = std::max({ most, std::abs(sound.left[i]), std::abs(sound.right[i]) });
        int begin = 0;      // without the time the sound took to come to the microphone
        while (begin < sound.samples && std::max(std::abs(sound.left[begin]), std::abs(sound.right[begin])) < most * 0.02f) ++begin;
        const int n = std::min(sound.samples - begin, int(sound.sampleRate * LONGEST));
        std::array<std::vector<float>, 2> h { std::vector<float>(size_t(std::max(1, n)), 0.f), std::vector<float>(size_t(std::max(1, n)), 0.f) };
        if (n <= 0 || most <= 0) h[0][0] = h[1][0] = 1;     // none: nothing changes
        else for (size_t c = 0; c < 2; ++c) {
            const float* from = (c ? sound.right : sound.left) + begin;
            double energy = 1e-12;
            for (int i = 0; i < n; ++i) energy += double(from[i]) * from[i];
            for (int i = 0; i < n; ++i) h[c][size_t(i)] = from[i] * float(0.8 / std::sqrt(energy)) * std::min(1.f, float(n - i) / float(std::max(1, n / 8)));
        }
        auto made = std::make_unique<Impulse>(h[0].data(), h[1].data(), int(h[0].size()));
        delete old.exchange(nullptr);
        delete ready.exchange(made.release());
    }
    void prepare(float s) override {
        sr = s;
        room.prepare(int(sr * LONGEST) + 64);
        static constexpr float q[4] = { 0.5098f, 0.6013f, 0.9f, 2.5629f };
        const float top = std::min(18000.f, sr * 0.42f);
        for (auto& c : ch) {
            for (size_t i = 0; i < 4; ++i) {
                c.up[i].set(Biquad::LowPass, sr * OVER, top, q[i]);
                c.down[i].set(Biquad::LowPass, sr * OVER, top, q[i]);
            }
            for (auto& f : c.dc) f.set(Biquad::HighPass, sr * OVER, 18, 0.7071f);
        }
        drive.setTime(sr, 0.02f);
        level.setTime(sr, 0.02f);
        last.fill(-1e9f);
        reset();
    }
    void reset() override {
        for (auto& c : ch) c.each([](auto& f) { f.reset(); });
        room.reset();
        first = true;
    }
    void process(float* L, float* R, int n, const float* p, const kit::ProcessContext&, const kit::NoteEvent*, int) override {
        using namespace AmpP;
        if (!std::equal(p, p + Count, last.begin())) tune(p);
        const Voicing& v = kVoicings[std::clamp(int(p[Model]), 0, 3)];
        // The gain is shared between the tubes, which all colour the sound a little
        drive.target = dbToGain((v.low + (v.high - v.low) * p[Gain]) / float(v.stages));
        level.target = v.level * dbToGain(p[Output] + 2 - 5 * p[Gain]);
        if (first) { drive.reset(drive.target); level.reset(level.target); first = false; }
        takeCab();
        const bool box = p[Speaker] < 3.5f, own = p[Speaker] > 4.5f && room.current();
        for (int i = 0; i < n; ++i) {
            const float d = drive.next(), g = level.next();
            for (int side = 0; side < 2; ++side) {
                Channel& c = ch[size_t(side)];
                float& io = side == 0 ? L[i] : R[i];
                const float x = c.tight.process(io);
                float y = 0;
                for (int o = 0; o < OVER; ++o) {
                    float s = o == 0 ? x * OVER : 0.f;
                    for (auto& f : c.up) s = f.process(s);
                    for (int t = 0; t < v.stages; ++t) s = c.dc[size_t(t)].process(c.tubes[size_t(t)].process(curve, s * d, t % 2 ? -v.bias : v.bias));
                    s = c.presence.process(c.treble.process(c.middle.process(c.bass.process(s))));
                    s = c.power.process(curve, s * 0.8f) * 1.25f;     // the power tubes, the last to give way
                    for (auto& f : c.down) s = f.process(s);
                    y = s;
                }
                if (box) {
                    y = c.bite.process(c.hollow.process(c.thump.process(c.cut.process(y))));
                    y = c.top[1].process(c.top[0].process(y));
                }
                io = y * g;
            }
        }
        if (own) room.process(L, R, L, R, n);
    }
};

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar Amp", "Fx|Distortion", { 0xA07951EA, 0xCFAD48C0, 0xBDAF4069, 0xB7E0C6EE }, false, false, "",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::plugins::table(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::plugins::Amp()); } } })
