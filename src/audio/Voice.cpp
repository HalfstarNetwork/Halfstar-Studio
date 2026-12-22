#include "Voice.h"
#include "halfstar/kit/Dsp.h"

#include <QFileInfo>
#include <QHash>
#include <algorithm>
#include <cmath>
#include <mutex>

namespace halfstar::voice {

namespace {

struct Frame { float pitch = -1; float level = 0; };    // MIDI key with cents, -1 when there is none

// Voices and basses need no more than 5 kHz: a third of the samples, nine times faster
std::vector<float> lighter(const std::vector<float>& x, float sr, int by) {
    dsp::Biquad low[2];
    for (auto& f : low) f.set(dsp::Biquad::LowPass, sr, sr / float(by) * 0.35f, 0.707f);
    std::vector<float> out;
    out.reserve(x.size() / size_t(by) + 1);
    for (size_t i = 0; i < x.size(); ++i) {
        const float v = low[1].process(low[0].process(x[i]));
        if (i % size_t(by) == 0) out.push_back(v);
    }
    return out;
}

// Pitch of each frame with YIN (de Cheveigné and Kawahara), between 50 and 1200 Hz
std::vector<Frame> listen(const std::vector<float>& x, double sr) {
    const int longest = int(sr / 50), shortest = std::max(2, int(sr / 1200)), size = longest;
    std::vector<Frame> out;
    std::vector<double> d(size_t(longest) + 2, 1.0);
    for (double t = 0; int(t * sr) < int(x.size()); t += STEP) {
        // the window is centred on the frame, as are the two copies that are compared
        const int at = int(t * sr) - longest;
        auto value = [&](int i) { return i >= 0 && i < int(x.size()) ? double(x[size_t(i)]) : 0.0; };
        double energy = 0;
        for (int i = longest / 2; i < longest * 3 / 2; ++i) energy += value(at + i) * value(at + i);
        Frame f;
        f.level = float(std::sqrt(energy / longest));
        if (f.level > 1e-4f) {
            double running = 0;
            for (int lag = 1; lag <= longest; ++lag) {
                double sum = 0;
                const int from = at + (longest - lag) / 2;
                for (int i = 0; i < size; ++i) { const double e = value(from + i) - value(from + i + lag); sum += e * e; }
                running += sum;
                d[size_t(lag)] = running > 0 ? sum * lag / running : 1.0;
            }
            int lag = shortest;
            while (lag < longest && d[size_t(lag)] > 0.18) ++lag;
            if (lag < longest) {
                while (lag + 1 < longest && d[size_t(lag) + 1] < d[size_t(lag)]) ++lag;
                const double l = d[size_t(lag) - 1], c = d[size_t(lag)], r = d[size_t(lag) + 1], bend = l - 2 * c + r;
                const double period = lag + (bend > 1e-12 ? std::clamp(0.5 * (l - r) / bend, -0.5, 0.5) : 0.0);
                f.pitch = float(69 + 12 * std::log2(sr / period / 440.0));
            }
        }
        out.push_back(f);
    }
    return out;
}

float middle(std::vector<float> v) {
    if (v.empty()) return 0;
    std::nth_element(v.begin(), v.begin() + long(v.size() / 2), v.end());
    return v[v.size() / 2];
}

} // namespace

Contour contour(const std::vector<float>& mono, float sampleRate) {
    const int by = std::max(1, int(sampleRate / 15000));
    std::vector<Frame> f = listen(lighter(mono, sampleRate, by), double(sampleRate) / by);
    const int n = int(f.size());
    Contour out;
    out.pitch.assign(size_t(n), -1.f);
    out.level.assign(size_t(n), 0.f);
    float loudest = 0;
    for (const Frame& x : f) loudest = std::max(loudest, x.level);
    if (loudest < 1e-3f) return out;
    for (Frame& x : f) if (x.level < loudest * 0.06f) x.pitch = -1;     // breaths, the room

    // A frame on the wrong octave between good ones is corrected by its neighbours
    for (int i = 0; i < n; ++i) {
        std::vector<float> around;
        for (int k = std::max(0, i - 3); k <= std::min(n - 1, i + 3); ++k) if (f[size_t(k)].pitch >= 0) around.push_back(f[size_t(k)].pitch);
        if (f[size_t(i)].pitch >= 0 && around.size() >= 3) out.pitch[size_t(i)] = middle(around);
        out.level[size_t(i)] = f[size_t(i)].level;
    }

    return out;
}

std::vector<Sung> notes(const Contour& heard, float* tuned) {
    const std::vector<float>& f = heard.level;
    const std::vector<float> pitch = heard.pitch;
    const int n = int(pitch.size());
    float loudest = 0;
    for (const float x : f) loudest = std::max(loudest, x);
    if (tuned) *tuned = 0;
    if (loudest < 1e-3f) return {};
    // The tuning of the singer: where the notes fall between the keys, on average
    double c = 0, s = 0;
    for (int i = 0; i < n; ++i) if (pitch[size_t(i)] >= 0) { const double a = 2 * M_PI * pitch[size_t(i)]; c += std::cos(a) * f[size_t(i)]; s += std::sin(a) * f[size_t(i)]; }
    const float tuning = float(std::atan2(s, c) / (2 * M_PI));
    if (tuned) *tuned = tuning;

    std::vector<Sung> out;
    constexpr int kShortest = 6;        // frames: 60 ms
    std::vector<float> held, waiting;   // pitches of the note, and of what may be the next one
    int start = -1, since = 0, silent = 0;
    float peak = 0;
    auto finish = [&](int end) {
        if (start >= 0 && end - start >= kShortest && !held.empty())
            out.push_back({ start * STEP, end * STEP, middle(held), std::clamp(0.3f + 0.7f * std::sqrt(peak / loudest), 0.3f, 1.f) });
        start = -1;
        held.clear();
        waiting.clear();
        peak = 0;
        silent = 0;
    };
    auto begin = [&](int at) { start = at; };
    for (int i = 0; i < n; ++i) {
        const float p = pitch[size_t(i)], level = f[size_t(i)];
        if (start >= 0) {
            // The same note sung again: the voice falls, then rises
            float low = level;
            for (int k = std::max(start + 3, i - 8); k < i; ++k) low = std::min(low, f[size_t(k)]);
            if (i - start > kShortest && low < level * 0.45f && low < peak * 0.6f && (i + 1 >= n || f[size_t(i) + 1] > level)) { finish(i - 2); begin(i - 2); }
        }
        if (p < 0) {
            if (start >= 0 && ++silent >= 4) finish(i - silent + 1);
            continue;
        }
        if (start < 0) begin(i);
        silent = 0;
        peak = std::max(peak, level);
        const float now = held.size() >= 3 ? middle(held) : p;
        if (std::abs(p - now) > 0.7f) {
            // Another note, if it stays: a slide or a vibrato comes back
            if (waiting.empty()) since = i;
            waiting.push_back(p);
            if (waiting.size() >= 5 && std::abs(waiting.back() - waiting[waiting.size() - 4]) < 0.5f) {
                const std::vector<float> next(waiting.end() - 4, waiting.end());
                finish(since);
                begin(since);
                held = next;
                peak = level;
            }
        } else {
            waiting.clear();
            held.push_back(p);
        }
    }
    finish(n);
    return out;
}

std::shared_ptr<const Contour> contourOf(const QString& path) {
    static std::mutex mutex;
    static QHash<QString, std::shared_ptr<const Contour>> known;
    const QFileInfo info(path);
    const QString key = QStringLiteral("%1|%2|%3").arg(path).arg(info.size()).arg(info.lastModified().toMSecsSinceEpoch());
    {
        std::lock_guard g(mutex);
        if (const auto it = known.constFind(key); it != known.constEnd()) return *it;
    }
    const SamplePtr s = SampleCache::instance().get(path);
    if (!s) return nullptr;
    std::vector<float> mono(s->left.size());
    for (size_t i = 0; i < mono.size(); ++i) mono[i] = 0.5f * (s->left[i] + s->right[i]);
    auto c = std::make_shared<const Contour>(contour(mono, s->sampleRate));
    std::lock_guard g(mutex);
    if (known.size() > 200) known.clear();
    known.insert(key, c);
    return c;
}

float Contour::at(double seconds) const {
    const double x = seconds / STEP;
    const int i = int(std::floor(x));
    const auto get = [&](int k) { return k >= 0 && k < int(pitch.size()) ? pitch[size_t(k)] : -1.f; };
    const float a = get(i), b = get(i + 1);
    if (a < 0 || b < 0) return std::max(a, b);
    // From one note to the next, no pitch in between was sung for long
    return std::abs(a - b) > 3 ? (x - i < 0.5 ? a : b) : a + (b - a) * float(x - i);
}

// ---------------------------------------------------------------------------
// Moving notes
// ---------------------------------------------------------------------------
static float within(const Contour& c, const VoiceNote& n, double seconds) {
    const float now = c.at(seconds);
    const float wander = now < 0 ? 0.f : std::clamp(now - n.pitch, -2.f, 2.f);
    return std::clamp(n.target - n.pitch - n.steady * wander, -24.f, 24.f);
}

float shiftAt(const Contour& c, const std::vector<VoiceNote>& notes, double seconds) {
    // Around each note, 15 ms to go to the next one, or back to the recording
    constexpr double EDGE = 0.015;
    double sum = 0, weight = 0;
    for (const VoiceNote& n : notes) {
        if (seconds < n.from - EDGE || seconds > n.to + EDGE) continue;
        const double w = std::clamp(std::min(seconds - n.from, n.to - seconds) / (2 * EDGE) + 0.5, 0.0, 1.0);
        sum += w * within(c, n, seconds);
        weight += w;
    }
    return float(weight > 1 ? sum / weight : sum);
}

// Pitch-synchronous overlap and add: the periods of the voice are cut out one by one, and laid down
// closer together or further apart. Each keeps its shape, so the vowels stay what they are
SamplePtr retuned(const Sample& s, const Contour& c, const std::vector<VoiceNote>& notes) {
    auto out = std::make_shared<Sample>(s);
    const double sr = s.sampleRate;
    const int frames = s.frames(), looks = int(c.pitch.size());
    std::vector<float> mono(static_cast<size_t>(frames));
    {
        dsp::Biquad low;            // its fundamental and first formant tell where the periods are
        low.set(dsp::Biquad::LowPass, float(sr), 1200, 0.707f);
        for (int i = 0; i < frames; ++i) mono[size_t(i)] = low.process(0.5f * (s.left[size_t(i)] + s.right[size_t(i)]));
    }
    const auto period = [&](double at) {
        const float p = c.at(at / sr);
        return p < 0 ? 0.0 : sr / (440.0 * std::pow(2.0, (double(p) - 69) / 12));
    };
    for (int first = 0; first < looks; ++first) {
        if (c.pitch[size_t(first)] < 0) continue;
        int last = first;
        while (last + 1 < looks && c.pitch[size_t(last) + 1] >= 0) ++last;
        bool moves = false;
        for (int i = first; i <= last && !moves; ++i) moves = std::abs(shiftAt(c, notes, i * STEP)) > 0.01f;
        const int from = int(first * STEP * sr), to = std::min(frames, int(last * STEP * sr));
        first = last;
        if (!moves || to - from < int(0.02 * sr)) continue;

        // Marks: one per period, each where the sound is most like the one before
        std::vector<double> marks;
        {
            const int T = int(std::lround(period(from)));
            int best = from;
            for (int i = from; i < std::min(to, from + T); ++i) if (std::abs(mono[size_t(i)]) > std::abs(mono[size_t(best)])) best = i;
            marks.push_back(best);
        }
        while (true) {
            const double T = period(marks.back());
            if (T < 2 || marks.back() + T >= to) break;
            const int before = int(std::lround(marks.back())), guess = int(std::lround(marks.back() + T)), half = int(T / 2), reach = std::max(1, int(T * 0.12));
            double best = -1e18;
            int at = guess;
            for (int k = guess - reach; k <= guess + reach; ++k) {
                if (before - half < 0 || k + half >= frames) continue;
                double same = 0;
                for (int i = -half; i <= half; ++i) { const double e = double(mono[size_t(before + i)]) - mono[size_t(k + i)]; same -= e * e; }
                if (same > best) { best = same; at = k; }
            }
            marks.push_back(std::max(marks.back() + T * 0.5, double(at)));
        }
        if (marks.size() < 3) continue;

        const size_t size = size_t(to - from);
        std::vector<float> l(size, 0.f), r(size, 0.f), weight(size, 0.f);
        size_t k = 0;
        for (double place = marks.front(); place < to;) {
            while (k + 1 < marks.size() && std::abs(marks[k + 1] - place) <= std::abs(marks[k] - place)) ++k;
            const double T = k + 1 < marks.size() ? marks[k + 1] - marks[k] : marks[k] - marks[k - 1];
            const int width = std::max(2, int(T)), source = int(std::lround(marks[k])), goal = int(std::lround(place)) - from;
            for (int i = -width; i <= width; ++i) {
                const int a = source + i, b = goal + i;
                if (a < 0 || a >= frames || b < 0 || b >= int(size)) continue;
                const float w = 0.5f + 0.5f * float(std::cos(M_PI * i / (width + 1)));
                l[size_t(b)] += s.left[size_t(a)] * w;
                r[size_t(b)] += s.right[size_t(a)] * w;
                weight[size_t(b)] += w;
            }
            place += T / std::pow(2.0, double(shiftAt(c, notes, place / sr)) / 12);
        }
        // What is around, and the ends, are those of the recording
        const int fade = std::min(int(size) / 3, int(0.006 * sr));
        for (size_t i = 0; i < size; ++i) {
            const float in = std::min(1.f, float(std::min(i, size - 1 - i)) / float(std::max(1, fade)));
            // periods closer together do not add up entirely
            const float w = weight[i] > 1.f ? std::pow(weight[i], 0.6f) : std::max(0.3f, weight[i]);
            const size_t at = size_t(from) + i;
            out->left[at] += (l[i] / w - out->left[at]) * in;
            out->right[at] += (r[i] / w - out->right[at]) * in;
        }
    }
    out->computePeaks();
    return out;
}

} // namespace halfstar::voice
