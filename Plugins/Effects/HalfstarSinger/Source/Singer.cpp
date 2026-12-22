// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Singer — VST3 plugin built with the Halfstar Plugin Kit.
//
// A voice is a row of small bursts, one for each beat of the vocal cords, shaped by the mouth. Each
// burst is cut out, two periods long, and laid down again (pitch-synchronous overlap and add,
// Moulines and Charpentier, 1990): closer together the voice is higher; played faster or slower
// themselves, the mouth is smaller or bigger. The two do not depend on each other.
#include "halfstar/kit/Dsp.h"
#include "halfstar/kit/Vst3Plugin.h"

#include <array>

namespace halfstar::plugins {

using namespace halfstar::dsp;

namespace SingerP { enum { Pitch, Formant, Robot, Note, Breath, Second, Third, Choir, Spread, Mix, Count }; }

static constexpr int INTERVALS[] = { 0, -12, -7, -5, 3, 4, 5, 7, 12 };

static const kit::ParamTable& table() {
    using namespace kit;
    static const std::vector<std::string> intervals = { "None", "Octave under", "Fifth under", "Fourth under", "Minor third", "Major third", "Fourth", "Fifth", "Octave above" };
    static const ParamTable t = {
        P("Pitch", -24, 24, 0, Kind::Linear, "st", "Voice"),
        P("Formant", -12, 12, 0, Kind::Linear, "st", "Voice"),
        B("Robot", false, "Robot"),
        P("Robot note", 24, 72, 45, Kind::Int, "", "Robot"),
        P("Breath", 0, 1, 0, Kind::Linear, "%", "Voice"),
        C("Second voice", intervals, 0, "Choir"),
        C("Third voice", intervals, 0, "Choir"),
        P("Choir", 0, 1, 0.6f, Kind::Linear, "%", "Choir"),
        P("Spread", 0, 1, 0.6f, Kind::Linear, "%", "Choir"),
        P("Mix", 0, 1, 1, Kind::Linear, "%", "Output"),
    };
    return t;
}

class Singer : public kit::Processor {
    static constexpr float LOWEST = 62, HIGHEST = 900;      // Hz: what a voice can sing
    static constexpr int VOICES = 3, GRAINS = 40;
    struct Grain {
        double from = 0;            // its middle, in the sound that came in
        float at = 0, half = 0, step = 1, gain = 0;     // samples since it began, half of its length, speed
        int voice = -1;
    };
    struct Mark { double at = 0; float period = 0; bool sung = false; };

    float sr = 48000;
    std::vector<float> past;        // what came in, both sides together
    std::array<std::vector<float>, 2> dry;
    int64_t now = 0;                // samples that came in
    int late = 0, longest = 0;
    // The period, looked for on one sample out of a few
    std::vector<float> thin, alikeness;
    std::array<Biquad, 2> soft;
    int skip = 4, skipped = 0, thinAt = 0, since = 0;
    float period = 240, guess = 0;
    bool sung = false;
    std::array<Mark, 128> marks;    // the middle of each burst
    int markCount = 0;
    std::array<double, VOICES> next {}, laid {};     // where the next burst goes, where the last one went
    std::array<Grain, GRAINS> grains;
    std::array<Smoothed, VOICES> level;
    Smoothed mix;
    Rng rng;
    bool first = true;

    float input(double at) const {
        const double whole = std::floor(at);
        const float f = float(at - whole);
        const int64_t i = int64_t(whole), n = int64_t(past.size());
        const auto x = [&](int64_t k) { return k < 0 || k <= now - n || k > now - 1 ? 0.f : past[size_t(k % n)]; };
        const float a = x(i - 1), b = x(i), c = x(i + 1), d = x(i + 2);
        return b + 0.5f * f * (c - a + f * (2 * a - 5 * b + 4 * c - d + f * (3 * (b - c) + d - a)));
    }

    void listen() {
        const float rate = sr / float(skip);
        const int most = int(rate / LOWEST) + 2, window = int(thin.size()) - most, n = int(thin.size());
        std::array<float, 2048> x;
        for (int i = 0; i < n; ++i) x[size_t(i)] = thin[size_t((thinAt + i) % n)];
        double head = 0, tail = 0;
        for (int i = 0; i < window; ++i) head += double(x[size_t(i)]) * x[size_t(i)];
        tail = head;
        for (int d = 0; d < most; ++d) {
            float sum[4] = {};
            for (int i = 0; i + 4 <= window; i += 4) for (int k = 0; k < 4; ++k) sum[k] += x[size_t(i + k)] * x[size_t(i + k + d)];
            alikeness[size_t(d)] = float(2 * double(sum[0] + sum[1] + sum[2] + sum[3]) / std::max(1e-9, head + tail));
            tail += double(x[size_t(window + d)]) * x[size_t(window + d)] - double(x[size_t(d)]) * x[size_t(d)];
        }
        int from = 1;
        while (from < most && alikeness[size_t(from)] > 0) ++from;
        from = std::max(from, int(rate / HIGHEST));
        float best = 0;
        for (int d = from; d + 1 < most; ++d) best = std::max(best, alikeness[size_t(d)]);
        sung = best > (sung ? 0.6f : 0.75f) && head / window > 1e-7;
        if (!sung) return;
        for (int d = from; d + 1 < most; ++d) {
            const float b = alikeness[size_t(d)], a = alikeness[size_t(d) - 1], c = alikeness[size_t(d) + 1];
            if (b < best * 0.9f || b < a || b < c) continue;
            const float bend = a - 2 * b + c;
            period = (float(d) + (bend < 0 ? std::clamp(0.5f * (a - c) / bend, -0.5f, 0.5f) : 0.f)) * float(skip);
            break;
        }
    }
    const Mark& mark(int back) const { return marks[size_t((markCount - 1 - back) % int(marks.size()))]; }
    // The burst after the last one: a period later, where the sound looks most like the burst before
    void findMark() {
        const Mark last = markCount ? mark(0) : Mark { double(now) - double(longest) * 2, period, false };
        const float step = sung ? period : sr * 0.006f;
        double at = last.at + double(step);
        if (sung && last.sung) {
            const int reach = std::max(2, int(step * 0.12f)), half = int(step * 0.6f), hop = std::max(1, half / 32), jump = std::max(1, reach / 10);
            const int64_t from = std::llround(last.at), to = std::llround(at);
            const auto alike = [&](int d) {
                float sum = 0, own = 1e-9f;
                for (int k = -half; k <= half; k += hop) { const float a = whole(from + k), b = whole(to + d + k); sum += a * b; own += b * b; }
                return sum / std::sqrt(own);
            };
            int place = 0;
            float best = -1e9f;
            for (int d = -reach; d <= reach; d += jump) if (const float v = alike(d); v > best) { best = v; place = d; }
            for (int width = jump / 2; width > 0; width /= 2) for (const int d : { place - width, place + width }) if (const float v = alike(d); v > best) { best = v; place = d; }
            const float a = alike(place - 1), c = alike(place + 1), bend = a - 2 * best + c;
            at = last.at + double(to + place - from) + double(bend < 0 ? std::clamp(0.5f * (a - c) / bend, -0.5f, 0.5f) : 0.f);
        } else if (sung) {
            // The first one: its loudest moment
            float most = -1;
            int place = 0;
            for (int d = -int(step * 0.5f); d < int(step * 0.5f); ++d) if (const float v = std::abs(whole(int64_t(at) + d)); v > most) { most = v; place = d; }
            at = std::max(last.at + 1, at + place);
        }
        marks[size_t(markCount % int(marks.size()))] = { at, sung && last.sung ? float(at - last.at) : step, sung };
        ++markCount;
    }
    float whole(int64_t k) const { const int64_t n = int64_t(past.size()); return k < 0 || k <= now - n || k > now - 1 ? 0.f : past[size_t(k % n)]; }

public:
    void prepare(float s) override {
        sr = s;
        longest = int(sr / LOWEST) + 2;
        late = int(float(longest) * 2.6f);
        past.assign(size_t(longest * 8 + int(sr * 0.1f)), 0.f);
        for (auto& d : dry) d.assign(size_t(late), 0.f);
        skip = std::max(1, int(sr / 12000));
        const float rate = sr / float(skip);
        thin.assign(std::min<size_t>(2048, size_t(rate * 0.022f) + size_t(rate / LOWEST) + 2), 0.f);
        alikeness.assign(size_t(rate / LOWEST) + 4, 0.f);
        soft[0].set(Biquad::LowPass, sr, 1800, 0.5412f);
        soft[1].set(Biquad::LowPass, sr, 1800, 1.3066f);
        for (auto& l : level) l.setTime(sr, 0.03f);
        mix.setTime(sr, 0.03f);
        reset();
    }
    void reset() override {
        std::fill(past.begin(), past.end(), 0.f);
        std::fill(thin.begin(), thin.end(), 0.f);
        for (auto& d : dry) std::fill(d.begin(), d.end(), 0.f);
        for (auto& f : soft) f.reset();
        now = 0;
        skipped = thinAt = since = markCount = 0;
        period = sr * 0.006f;
        sung = false;
        next.fill(0);
        laid.fill(0);
        grains.fill({});
        rng = {};
        first = true;
    }
    int latency() const override { return late; }
    void process(float* L, float* R, int n, const float* p, const kit::ProcessContext&, const kit::NoteEvent*, int) override {
        using namespace SingerP;
        const float mouth = std::exp2(p[Formant] / 12);
        const bool robot = p[Robot] >= 0.5f;
        const float tone = sr / (440 * std::exp2((p[Note] - 69) / 12));
        const std::array<int, VOICES> choice { 0, std::clamp(int(p[Second] + 0.5f), 0, 8), std::clamp(int(p[Third] + 0.5f), 0, 8) };
        std::array<float, VOICES> speed;
        for (size_t v = 0; v < VOICES; ++v) {
            speed[v] = std::exp2((p[Pitch] + float(INTERVALS[choice[v]])) / 12);
            level[v].target = v == 0 ? 1.f : choice[v] ? p[Choir] : 0.f;
            if (first) level[v].reset(level[v].target);
        }
        mix.target = p[Mix];
        if (first) mix.reset(p[Mix]);
        first = false;
        const std::array<float, VOICES> side { 0, -p[Spread], p[Spread] };
        for (int i = 0; i < n; ++i) {
            const float x = (L[i] + R[i]) * 0.5f;
            past[size_t(now % int64_t(past.size()))] = x;
            ++now;
            const float low = soft[1].process(soft[0].process(x));
            if (++skipped == skip) { skipped = 0; thin[size_t(thinAt)] = low; thinAt = (thinAt + 1) % int(thin.size()); }
            if (++since >= int(sr * 0.005f)) { since = 0; listen(); }
            // Marks as far as there is a whole period after them
            while (!markCount || mark(0).at + double(longest) * 1.3 < double(now)) findMark();

            const double heard = double(now - 1 - late);        // the moment that is played
            for (size_t v = 0; v < VOICES; ++v) {
                if (level[v].target <= 0 && level[v].cur < 1e-4) { next[v] = heard; continue; }
                if (!(next[v] >= heard - double(longest))) next[v] = heard;
                // Each turn goes forward by eight samples at least: it ends
                for (int tries = 0; tries < 512; ++tries) {
                    // The burst that is the closest to this moment
                    int back = 0;
                    while (back + 1 < std::min(markCount, int(marks.size())) && std::abs(mark(back + 1).at - next[v]) <= std::abs(mark(back).at - next[v])) ++back;
                    const Mark& m = mark(back);
                    const float half = std::min(m.period / mouth, float(longest) * 1.2f);
                    if (next[v] - double(half) > heard) break;      // it does not begin yet
                    const bool still = m.sung && !robot && std::abs(speed[v] - 1) < 1e-4f;     // it stays on its bursts
                    // Never back to the one before, when the next burst is still far away
                    if (still && m.at > laid[v] + 4) next[v] = m.at;
                    laid[v] = next[v];
                    const float every = !m.sung ? m.period : robot ? tone / speed[v] : m.period / speed[v];
                    Grain* g = nullptr;
                    for (auto& c : grains) if (c.voice < 0) { g = &c; break; }
                    const double shake = double(p[Breath] * rng.next() * m.period * 0.5f);
                    if (g) {
                        g->voice = int(v);
                        g->half = half;
                        g->step = mouth;
                        g->from = m.sung ? m.at + shake : next[v];
                        g->at = float(heard - next[v]);         // before 0: it begins later
                        g->gain = std::sqrt(std::min(4.f, every / g->half));
                    }
                    next[v] += double(std::max(8.f, every));
                }
                level[v].next();
            }
            float left = 0, right = 0;
            for (auto& g : grains) {
                if (g.voice < 0) continue;
                const float place = g.at;           // from its middle
                if (place > g.half) { g.voice = -1; continue; }
                if (place > -g.half) {
                    const float w = 0.5f + 0.5f * std::cos(PI * place / g.half), y = input(g.from + double(place * g.step)) * w * g.gain * float(level[size_t(g.voice)].cur), pan = side[size_t(g.voice)];
                    left += y * std::min(1.f, 1 - pan);
                    right += y * std::min(1.f, 1 + pan);
                }
                g.at += 1;
            }
            const size_t place = size_t(now % int64_t(dry[0].size()));
            // The sound that did not change, as late
            const float a = dry[0][place], b = dry[1][place];
            dry[0][place] = L[i];
            dry[1][place] = R[i];
            const float m = mix.next();
            L[i] = a * (1 - m) + left * m;
            R[i] = b * (1 - m) + right * m;
        }
    }
};

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar Singer", "Fx|Pitch Shift", { 0x74E9C10B, 0x3DA84F57, 0xB26F81C4, 0x0E95D73A }, false, false, "",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::plugins::table(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::plugins::Singer()); } } })
