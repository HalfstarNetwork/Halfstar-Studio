// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Shimmer — VST3 plugin built with the Halfstar Plugin Kit.
//
// Eight delays that feed each other through a mix that neither adds nor loses energy (feedback delay
// network, J.-M. Jot, 1991). On the way, a part of the sound is replaced by itself at another pitch:
// each turn climbs a little more. What is taken is as loud as what is put, so it cannot run away.
#include "halfstar/kit/Dsp.h"
#include "halfstar/kit/Vst3Plugin.h"

#include <array>

namespace halfstar::plugins {

using namespace halfstar::dsp;

namespace ShimP { enum { Decay, Size, Pitch, Amount, Brightness, LowCut, PreDelay, Motion, Hold, Duck, Width, Mix, Count }; }

static const kit::ParamTable& table() {
    using namespace kit;
    static const ParamTable t = {
        P("Decay", 0.5f, 30, 5, Kind::Log, "s", "Space"),
        P("Size", 0.4f, 1.6f, 1, Kind::Linear, "%", "Space"),
        C("Pitch", { "Octave up", "Fifth up", "Octave and fifth", "Two octaves up", "Octave down", "A little apart" }, 0, "Shimmer"),
        P("Shimmer", 0, 1, 0.45f, Kind::Linear, "%", "Shimmer"),
        P("Brightness", 1000, 16000, 6500, Kind::Log, "Hz", "Space"),
        P("Low cut", 20, 1000, 180, Kind::Log, "Hz", "Space"),
        P("Pre-delay", 0, 250, 20, Kind::Linear, "ms", "Space"),
        P("Motion", 0, 1, 0.35f, Kind::Linear, "%", "Shimmer"),
        B("Hold", false, "Output"),
        P("Duck", 0, 1, 0, Kind::Linear, "%", "Output"),
        P("Width", 0, 1.5f, 1, Kind::Linear, "%", "Output"),
        P("Mix", 0, 1, 0.35f, Kind::Linear, "%", "Output"),
    };
    return t;
}

class Shimmer : public kit::Processor {
    static constexpr int LINES = 8, VOICES = 4, SLOW = 32;
    // Reads the last tenth of a second faster or slower, with two heads that take turns
    struct Shifter {
        std::vector<float> past;
        size_t at = 0;
        float head = 0;
        Biquad rumble;      // the lowest frequencies hardly change: they would add up with themselves
        float read(float late) const {
            float place = float(at) - late;
            if (place < 0) place += float(past.size());
            const size_t i = std::min(size_t(place), past.size() - 1), j = i + 1 == past.size() ? 0 : i + 1;
            const float f = place - float(i);
            return past[i] + (past[j] - past[i]) * f;
        }
        float process(float x, float ratio) {
            past[at] = rumble.process(x);
            if (++at == past.size()) at = 0;
            const float window = float(past.size()) - 8;
            head += (1 - ratio) / window;
            if (head < 0) head += 1; else if (head >= 1) head -= 1;
            const float other = head < 0.5f ? head + 0.5f : head - 0.5f;
            // The two add up to 1 at most: any more would grow at each turn
            const float rise = 1 - std::abs(2 * head - 1), share = rise * rise * (3 - 2 * rise);
            return read(3 + head * window) * share + read(3 + other * window) * (1 - share);
        }
    };
    float sr = 48000, heard = 0;
    std::array<DelayLine, LINES> lines;
    std::array<float, LINES> dark {}, turn {}, moved {}, moving {};     // how far each delay is moved, and by how much at each sample
    int slow = 0;
    std::array<Shifter, VOICES> shifters;
    std::array<DelayLine, 2> wait;
    std::array<std::array<DelayLine, 3>, 2> spread;
    Biquad low;
    float lowNow = 0;
    Smoothed size, amount, late, duck, width, mix, hold;
    bool first = true;

    static float allpass(DelayLine& d, float length, float x) {
        const float past = d.read(length), y = past - 0.6f * x;
        d.push(x + 0.6f * y);
        return y;
    }

public:
    void prepare(float s) override {
        sr = s;
        for (auto& l : lines) l.resize(int(sr * 0.2f));
        for (auto& w : wait) w.resize(int(sr * 0.26f) + 4);
        for (auto& c : spread) for (auto& d : c) d.resize(int(sr * 0.02f));
        for (size_t k = 0; k < VOICES; ++k) {
            shifters[k].past.assign(size_t(sr * (0.083f + 0.007f * float(k))), 0.f);
            shifters[k].rumble.set(Biquad::HighPass, sr, 70, 0.7071f);
        }
        size.setTime(sr, 0.3f);
        late.setTime(sr, 0.1f);
        for (auto* v : { &amount, &duck, &width, &mix, &hold }) v->setTime(sr, 0.03f);
        reset();
    }
    void reset() override {
        for (auto& l : lines) l.clear();
        for (auto& w : wait) w.clear();
        for (auto& c : spread) for (auto& d : c) d.clear();
        for (size_t k = 0; k < VOICES; ++k) { std::fill(shifters[k].past.begin(), shifters[k].past.end(), 0.f); shifters[k].at = 0; shifters[k].rumble.reset(); shifters[k].head = float(k) * 0.13f; }
        dark.fill(0);
        moved.fill(0);
        moving.fill(0);
        slow = 0;
        for (size_t k = 0; k < LINES; ++k) turn[k] = float(k) * 0.8f;
        low.reset();
        heard = lowNow = 0;
        first = true;
    }
    void process(float* L, float* R, int n, const float* p, const kit::ProcessContext&, const kit::NoteEvent*, int) override {
        using namespace ShimP;
        static constexpr float length[LINES] = { 0.0473f, 0.0567f, 0.0631f, 0.0719f, 0.0797f, 0.0883f, 0.0971f, 0.1093f };       // seconds, that never fall together
        static constexpr float in[2][LINES] = { { 1, 0, 1, 0, -1, 0, 1, 0 }, { 0, 1, 0, 1, 0, -1, 0, 1 } };
        static constexpr float ratios[6][VOICES] = { { 2, 2, 2, 2 }, { 1.4983f, 1.4983f, 1.4983f, 1.4983f }, { 2, 1.4983f, 2, 1.4983f }, { 4, 2, 4, 2 }, { 0.5f, 0.5f, 0.5f, 0.5f }, { 1.0058f, 0.9942f, 1.0041f, 0.9959f } };
        const auto& ratio = ratios[std::clamp(int(p[Pitch] + 0.5f), 0, 5)];
        const std::array<std::pair<Smoothed*, float>, 7> all { { { &size, p[Size] }, { &amount, p[Amount] }, { &late, 1 + p[PreDelay] * 0.001f * sr }, { &duck, p[Duck] }, { &width, p[Width] }, { &mix, p[Mix] }, { &hold, p[Hold] >= 0.5f ? 1.f : 0.f } } };
        for (const auto& [v, x] : all) { v->target = x; if (first) v->reset(x); }
        first = false;
        if (p[LowCut] != lowNow) { lowNow = p[LowCut]; low.set(Biquad::HighPass, sr, lowNow, 0.7071f); }
        const float soft = std::exp(-TWO_PI * std::min(p[Brightness], sr * 0.45f) / sr);
        std::array<float, LINES> keep, speed;
        for (size_t k = 0; k < LINES; ++k) {
            keep[k] = std::pow(10.f, -3 * length[k] * size.target / p[Decay]);
            speed[k] = TWO_PI * (0.11f + 0.043f * float(k)) * SLOW / sr;
        }
        const float sway = p[Motion] * 0.0011f * sr, up = std::exp(-1 / (0.005f * sr)), down = std::exp(-1 / (0.3f * sr));
        for (int i = 0; i < n; ++i) {
            const float level = std::max(std::abs(L[i]), std::abs(R[i]));
            heard = level + (heard - level) * (level > heard ? up : down);
            const float big = size.next(), wet = late.next(), shimmer = amount.next(), held = hold.next();
            std::array<float, 2> enter;
            for (size_t c = 0; c < 2; ++c) {
                wait[c].push(c ? R[i] : L[i]);
                float x = low.process(wait[c].read(wet), int(c)) * (1 - held);
                static constexpr float smear[2][3] = { { 0.0047f, 0.0083f, 0.0127f }, { 0.0053f, 0.0077f, 0.0139f } };
                for (size_t k = 0; k < 3; ++k) x = allpass(spread[c][k], smear[c][k] * sr, x);
                enter[c] = x;
            }
            std::array<float, LINES> v;
            float sum = 0;
            if (--slow <= 0) {
                slow = SLOW;
                for (size_t k = 0; k < LINES; ++k) {
                    turn[k] += speed[k];
                    if (turn[k] > TWO_PI) turn[k] -= TWO_PI;
                    moving[k] = (sway * (1 + std::sin(turn[k])) - moved[k]) / SLOW;
                }
            }
            for (size_t k = 0; k < LINES; ++k) {
                moved[k] += moving[k];
                v[k] = lines[k].read(length[k] * big * sr + moved[k]);
            }
            const float a = (v[0] - v[2] + v[4] - v[6]) * 0.5f, b = (v[1] - v[3] + v[5] - v[7]) * 0.5f;
            for (size_t k = 0; k < LINES; ++k) {
                dark[k] = v[k] + (dark[k] - v[k]) * soft * (1 - held);
                v[k] = dark[k] * (keep[k] + (1 - keep[k]) * held);
                sum += v[k];
            }
            for (float& x : v) x -= sum * (2.f / LINES);        // Householder
            // Two lines give their common part, which comes back higher and as loud
            const float s = shimmer * (1 - held), rest = std::sqrt(1 - s * s);
            for (size_t k = 0; k < VOICES; ++k) {
                const float common = (v[2 * k] + v[2 * k + 1]) * 0.70710678f, other = rest * common + s * shifters[k].process(common, ratio[k]) - common;
                v[2 * k] += other * 0.70710678f;
                v[2 * k + 1] += other * 0.70710678f;
            }
            for (size_t k = 0; k < LINES; ++k) {
                float x = v[k] + (in[0][k] * enter[0] + in[1][k] * enter[1]) * 0.5f;
                if (std::abs(x) > 1.5f) x = std::copysign(1.5f + std::tanh(std::abs(x) - 1.5f), x);
                lines[k].push(x);
            }
            const float m = mix.next(), out = m / (1 + duck.next() * 14 * heard);
            const float middle = (a + b) * 0.5f, side = (a - b) * 0.5f * width.next();
            L[i] = L[i] * (1 - m) + (middle + side) * out;
            R[i] = R[i] * (1 - m) + (middle - side) * out;
        }
    }
};

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar Shimmer", "Fx|Reverb", { 0x6C2BD847, 0x91F34E0A, 0xA05D7E32, 0x1E84B6F9 }, false, false, "",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::plugins::table(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::plugins::Shimmer()); } } })
