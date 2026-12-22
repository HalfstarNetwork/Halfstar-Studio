// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Echo — VST3 plugin built with the Halfstar Plugin Kit.
//
// Two delays, one for each side, that can feed each other. What comes back goes through the machine
// that is chosen: a tape that saturates and wavers, the dark chips of an analog pedal, or nothing.
#include "halfstar/kit/Dsp.h"
#include "halfstar/kit/Vst3Plugin.h"

#include <array>

namespace halfstar::plugins {

using namespace halfstar::dsp;

namespace EchoP { enum { Left, Right, Feedback, Cross, Machine, Age, Cloud, LowCut, HighCut, Duck, Hold, Mix, Count }; }

// In beats
static constexpr float TIMES[] = { 1 / 8.f, 1 / 6.f, 1 / 4.f, 1 / 3.f, 3 / 8.f, 1 / 2.f, 2 / 3.f, 3 / 4.f, 1.f, 3 / 2.f, 2.f, 4.f };

static const kit::ParamTable& table() {
    using namespace kit;
    static const std::vector<std::string> times = { "1/32", "1/16 triplet", "1/16", "1/8 triplet", "1/16 dotted", "1/8", "1/4 triplet", "1/8 dotted", "1/4", "1/4 dotted", "1/2", "1/1" };
    static const ParamTable t = [] {
        std::vector<std::string> right { "As the left" };
        right.insert(right.end(), times.begin(), times.end());
        return ParamTable {
            C("Left", times, 7, "Echo"),
            C("Right", right, 0, "Echo"),
            P("Feedback", 0, 1.1f, 0.45f, Kind::Linear, "%", "Echo"),
            P("Cross", 0, 1, 0, Kind::Linear, "%", "Echo"),
            C("Machine", { "Tape", "Analog", "Clean" }, 0, "Sound"),
            P("Age", 0, 1, 0.35f, Kind::Linear, "%", "Sound"),
            P("Cloud", 0, 1, 0, Kind::Linear, "%", "Sound"),
            P("Low cut", 20, 2000, 150, Kind::Log, "Hz", "Sound"),
            P("High cut", 500, 20000, 7000, Kind::Log, "Hz", "Sound"),
            P("Duck", 0, 1, 0, Kind::Linear, "%", "Output"),
            B("Hold", false, "Output"),
            P("Mix", 0, 1, 0.3f, Kind::Linear, "%", "Output"),
        };
    }();
    return t;
}

class Echo : public kit::Processor {
    static constexpr float LONGEST = 8;     // seconds: a bar at 30 BPM
    struct Line {
        std::vector<float> past;
        size_t at = 0;
        void push(float x) { past[at] = x; if (++at == past.size()) at = 0; }
        // Between two samples with a curve: a straight line would dull each echo a little more
        float read(double late) const {
            const double size = double(past.size()), place = double(at) - std::clamp(late, 3.0, size - 4) + size;
            const double whole = std::floor(place);
            const float f = float(place - whole);
            const size_t n = past.size(), i = size_t(whole) % n;
            const float a = past[(i + n - 1) % n], b = past[i], c = past[(i + 1) % n], d = past[(i + 2) % n];
            return b + 0.5f * f * (c - a + f * (2 * a - 5 * b + 4 * c - d + f * (3 * (b - c) + d - a)));
        }
    };
    // Smears the echoes: all-pass filters, a few more notes of the same sound each time around
    struct Haze {
        std::vector<float> past;
        size_t at = 0;
        float process(float x, float g) {
            float& cell = past[at];
            const float y = cell - g * x;
            cell = x + g * y;
            if (++at == past.size()) at = 0;
            return y;
        }
    };
    float sr = 48000;
    std::array<Line, 2> lines;
    std::array<std::array<Haze, 4>, 2> haze;
    std::array<double, 2> late { -1, -1 }, before { -1, -1 };       // the delays now, and the ones a clean machine comes from
    std::array<float, 2> blend { 1, 1 };
    std::array<Biquad, 2> cuts;
    float lowNow = 0, highNow = 0, heard = 0, wow = 0, flutter = 0, drift = 0, driftTo = 0;
    int driftIn = 0;
    Rng rng;
    Smoothed feedback, cross, age, cloud, duck, mix, hold;

public:
    void prepare(float s) override {
        sr = s;
        for (auto& l : lines) l.past.assign(size_t(LONGEST * sr) + 8, 0.f);
        static constexpr float lengths[2][4] = { { 0.0142f, 0.0233f, 0.0371f, 0.0537f }, { 0.0157f, 0.0251f, 0.0346f, 0.0569f } };
        for (size_t c = 0; c < 2; ++c) for (size_t k = 0; k < 4; ++k) haze[c][k].past.assign(size_t(lengths[c][k] * sr), 0.f);
        for (auto* v : { &feedback, &cross, &age, &cloud, &duck, &mix, &hold }) v->setTime(sr, 0.03f);
        reset();
    }
    void reset() override {
        for (auto& l : lines) { std::fill(l.past.begin(), l.past.end(), 0.f); l.at = 0; }
        for (auto& c : haze) for (auto& h : c) { std::fill(h.past.begin(), h.past.end(), 0.f); h.at = 0; }
        for (auto& c : cuts) c.reset();
        late = before = { -1, -1 };
        blend = { 1, 1 };
        lowNow = highNow = heard = wow = flutter = drift = driftTo = 0;
        driftIn = 0;
        rng = {};
    }
    void process(float* L, float* R, int n, const float* p, const kit::ProcessContext& ctx, const kit::NoteEvent*, int) override {
        using namespace EchoP;
        const int left = std::clamp(int(p[Left] + 0.5f), 0, 11), other = std::clamp(int(p[Right] + 0.5f), 0, 12), right = other ? other - 1 : left;
        const double beat = 60.0 / std::max(20.0, ctx.bpm) * double(sr);
        const std::array<double, 2> to { std::min(beat * double(TIMES[left]), double(sr * LONGEST) - 8), std::min(beat * double(TIMES[right]), double(sr * LONGEST) - 8) };
        const int machine = int(p[Machine] + 0.5f);     // 0 tape, 1 analog, 2 clean
        const bool first = late[0] < 0;
        const std::array<std::pair<Smoothed*, float>, 7> all { { { &feedback, p[Feedback] }, { &cross, p[Cross] }, { &age, p[Age] }, { &cloud, p[Cloud] }, { &duck, p[Duck] }, { &mix, p[Mix] }, { &hold, p[Hold] >= 0.5f ? 1.f : 0.f } } };
        for (const auto& [v, x] : all) { v->target = x; if (first) v->reset(x); }
        if (p[LowCut] != lowNow) { lowNow = p[LowCut]; cuts[0].set(Biquad::HighPass, sr, lowNow, 0.6f); }
        // The chips of an analog delay hear less the longer it is
        const float top = machine == 1 ? std::min(p[HighCut], 4200.f - 2000 * p[Age]) : p[HighCut];
        if (top != highNow) { highNow = top; cuts[1].set(Biquad::LowPass, sr, highNow, 0.6f); }
        const double glide = 1 - std::exp(-1.0 / (0.12 * double(sr)));
        const float up = std::exp(-1 / (0.005f * sr)), down = std::exp(-1 / (0.25f * sr));
        for (size_t c = 0; c < 2; ++c) {
            if (first) late[c] = before[c] = to[c];
            // A tape changes speed; a clean one goes from one echo to the other
            else if (machine == 2 && blend[c] >= 1 && std::abs(late[c] - to[c]) > 0.5) { before[c] = late[c]; late[c] = to[c]; blend[c] = 0; }
        }
        for (int i = 0; i < n; ++i) {
            const float old = age.next(), fb = feedback.next(), x = cross.next(), mist = cloud.next() * 0.65f, held = hold.next();
            float waver = 0;
            if (machine != 2) {
                wow += TWO_PI * 0.7f / sr;
                flutter += TWO_PI * 6.3f / sr;
                if (wow > TWO_PI) wow -= TWO_PI;
                if (flutter > TWO_PI) flutter -= TWO_PI;
                if (--driftIn <= 0) { driftIn = int(sr * 0.4f); driftTo = rng.next(); }     // no tape turns twice the same way
                drift += (driftTo - drift) * 1.5f / sr;
                waver = old * sr * (machine == 0 ? 0.0009f * std::sin(wow) + 0.00006f * std::sin(flutter) + 0.0012f * drift : 0.0004f * std::sin(wow));
            }
            std::array<float, 2> echo;
            for (size_t c = 0; c < 2; ++c) {
                if (machine != 2) { late[c] += (to[c] - late[c]) * glide; if (std::abs(to[c] - late[c]) < 0.01) late[c] = to[c]; }
                echo[c] = lines[c].read(late[c] + double(waver));
                if (blend[c] < 1) {
                    blend[c] = std::min(1.f, blend[c] + 1 / (0.05f * sr));
                    echo[c] = echo[c] * blend[c] + lines[c].read(before[c]) * (1 - blend[c]);
                }
            }
            const float in = std::max(std::abs(L[i]), std::abs(R[i]));
            heard = in + (heard - in) * (in > heard ? up : down);
            // One side only comes in when they feed each other: left, right, left...
            const float mono = (L[i] + R[i]) * 0.5f;
            const std::array<float, 2> enter { L[i] + (mono - L[i]) * x, R[i] * (1 - x) };
            for (size_t c = 0; c < 2; ++c) {
                const int ch = int(c);
                float back = echo[c] * (1 - x) + echo[1 - c] * x;
                back = cuts[1].process(cuts[0].process(back, ch), ch);
                if (mist > 0.001f) for (auto& h : haze[c]) back = h.process(back, mist);
                // Louder and louder, it saturates instead of exploding
                float y = back * fb + enter[c];
                if (machine == 0) { const float drive = 1 + 1.5f * old; y = std::tanh(y * drive * 0.7f) / (drive * 0.7f); }
                else if (machine == 1) { const float drive = 1 + old; y = softClip(y * drive) / drive; }
                else if (std::abs(y) > 1) y = std::copysign(1 + std::tanh(std::abs(y) - 1), y);
                // Held: what is there goes round as it is, and nothing comes in
                lines[c].push(y * (1 - held) + echo[c] * held);
            }
            const float m = mix.next(), wet = m / (1 + duck.next() * 14 * heard);
            L[i] = L[i] * (1 - std::max(0.f, m * 2 - 1)) + echo[0] * wet * 1.4f;
            R[i] = R[i] * (1 - std::max(0.f, m * 2 - 1)) + echo[1] * wet * 1.4f;
        }
    }
};

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar Echo", "Fx|Delay", { 0x37F0A1C5, 0xD24E4B96, 0x8B7C13EA, 0x59D6082F }, false, false, "",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::plugins::table(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::plugins::Echo()); } } })
