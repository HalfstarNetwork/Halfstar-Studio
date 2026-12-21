// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#include "Transcriber.h"
#include "halfstar/kit/Dsp.h"

#include <algorithm>
#include <cmath>

namespace halfstar::transcriber {

namespace {

constexpr double kFrame = 0.01;     // seconds between two looks at the sound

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
    for (double t = 0; int(t * sr) < int(x.size()); t += kFrame) {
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

std::vector<HeardNote> melody(const std::vector<float>& mono, float sampleRate) {
    const int by = std::max(1, int(sampleRate / 15000));
    std::vector<Frame> f = listen(lighter(mono, sampleRate, by), double(sampleRate) / by);
    const int n = int(f.size());
    float loudest = 0;
    for (const Frame& x : f) loudest = std::max(loudest, x.level);
    if (loudest < 1e-3f) return {};
    for (Frame& x : f) if (x.level < loudest * 0.06f) x.pitch = -1;     // breaths, the room

    // A frame on the wrong octave between good ones is corrected by its neighbours
    std::vector<float> pitch(size_t(n), -1.f);
    for (int i = 0; i < n; ++i) {
        std::vector<float> around;
        for (int k = std::max(0, i - 3); k <= std::min(n - 1, i + 3); ++k) if (f[size_t(k)].pitch >= 0) around.push_back(f[size_t(k)].pitch);
        if (f[size_t(i)].pitch >= 0 && around.size() >= 3) pitch[size_t(i)] = middle(around);
    }

    // The tuning of the singer: where the notes fall between the keys, on average
    double c = 0, s = 0;
    for (int i = 0; i < n; ++i) if (pitch[size_t(i)] >= 0) { const double a = 2 * dsp::PI * pitch[size_t(i)]; c += std::cos(a) * f[size_t(i)].level; s += std::sin(a) * f[size_t(i)].level; }
    const float tuning = float(std::atan2(s, c) / (2 * dsp::PI));
    for (float& p : pitch) if (p >= 0) p -= tuning;

    std::vector<HeardNote> out;
    constexpr int kShortest = 6;        // frames: 60 ms
    std::vector<float> held, waiting;   // pitches of the note, and of what may be the next one
    int start = -1, since = 0, silent = 0;
    float peak = 0;
    auto finish = [&](int end) {
        if (start >= 0 && end - start >= kShortest && !held.empty())
            out.push_back({ start * kFrame, end * kFrame, int(std::lround(middle(held))), std::clamp(0.3f + 0.7f * std::sqrt(peak / loudest), 0.3f, 1.f) });
        start = -1;
        held.clear();
        waiting.clear();
        peak = 0;
        silent = 0;
    };
    auto begin = [&](int at) { start = at; };
    for (int i = 0; i < n; ++i) {
        const float p = pitch[size_t(i)], level = f[size_t(i)].level;
        if (start >= 0) {
            // The same note sung again: the voice falls, then rises
            float low = level;
            for (int k = std::max(start + 3, i - 8); k < i; ++k) low = std::min(low, f[size_t(k)].level);
            if (i - start > kShortest && low < level * 0.45f && low < peak * 0.6f && (i + 1 >= n || f[size_t(i) + 1].level > level)) { finish(i - 2); begin(i - 2); }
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

std::vector<HeardHit> drums(const std::vector<float>& mono, float sampleRate) {
    // Each drum lives in its own part of the sound
    dsp::Biquad low[2], mid[2], high[2];
    for (auto& b : low) b.set(dsp::Biquad::LowPass, sampleRate, 110, 0.707f);
    mid[0].set(dsp::Biquad::HighPass, sampleRate, 1200, 0.707f);
    mid[1].set(dsp::Biquad::LowPass, sampleRate, 4500, 0.707f);
    for (auto& b : high) b.set(dsp::Biquad::HighPass, sampleRate, 7500, 0.707f);
    const int hop = std::max(1, int(sampleRate * 0.005));
    std::vector<float> level[3];
    float sum[3] = {};
    for (size_t i = 0; i < mono.size(); ++i) {
        const float x = mono[i];
        const float b[3] = { low[1].process(low[0].process(x)), mid[1].process(mid[0].process(x)), high[1].process(high[0].process(x)) };
        for (int k = 0; k < 3; ++k) sum[k] += b[k] * b[k];
        if ((i + 1) % size_t(hop) == 0) for (int k = 0; k < 3; ++k) { level[k].push_back(std::sqrt(sum[k] / float(hop))); sum[k] = 0; }
    }
    const int n = int(level[0].size());

    // Hits of one band: places where it rises well above what came before
    struct Rise { int at; float size; };
    auto rises = [&](const std::vector<float>& v, int gap, float least) {
        std::vector<Rise> l;
        const float top = v.empty() ? 0.f : *std::max_element(v.begin(), v.end());
        if (top < 1e-3f) return l;
        for (int i = 0; i < n; ++i) {
            float before = 0, after = 0;
            for (int k = std::max(0, i - 4); k < i; ++k) before = std::max(before, v[size_t(k)]);
            for (int k = i; k < std::min(n, i + 4); ++k) after = std::max(after, v[size_t(k)]);
            const float size = (after - before) / top;
            if (size < least || after < before * 1.6f) continue;
            if (!l.empty() && i - l.back().at < gap) { if (size > l.back().size && i - l.back().at < 4) l.back() = { l.back().at, size }; continue; }
            l.push_back({ i, size });
        }
        return l;
    };
    // The click of a kick is over in a hundredth of a second, a snare goes on: what counts for a
    // snare is the sound that follows its hit
    auto after = [&](const std::vector<float>& v, int at) {
        float sum = 0;
        for (int k = at + 3; k < std::min(n, at + 11); ++k) sum += v[size_t(k)];
        return sum / 8;
    };
    const auto kicks = rises(level[0], 16, 0.22f), hats = rises(level[2], 8, 0.12f);
    std::vector<Rise> snares = rises(level[1], 16, 0.12f);
    float loudest = 0;
    for (Rise& r : snares) {
        const float body = after(level[1], r.at);
        r.size = body > after(level[0], r.at) * 0.2f ? body - (r.at >= 14 ? after(level[1], r.at - 14) : 0.f) : 0.f;
        loudest = std::max(loudest, r.size);
    }
    for (Rise& r : snares) r.size /= std::max(1e-6f, loudest);
    std::erase_if(snares, [](const Rise& r) { return r.size < 0.6f; });
    auto loud = [](float size) { return std::clamp(0.35f + 0.65f * std::sqrt(size), 0.35f, 1.f); };
    std::vector<HeardHit> out;
    for (const Rise& r : kicks) out.push_back({ r.at * 0.005, Drum::Kick, loud(r.size) });
    for (const Rise& r : snares) out.push_back({ r.at * 0.005, Drum::Snare, loud(r.size) });
    for (const Rise& r : hats) {
        // A snare is heard up there too
        const bool snare = std::any_of(snares.begin(), snares.end(), [&](const Rise& s) { return std::abs(s.at - r.at) < 6; });
        if (!snare) out.push_back({ r.at * 0.005, Drum::Hat, loud(r.size) });
    }
    std::sort(out.begin(), out.end(), [](const HeardHit& a, const HeardHit& b) { return a.at < b.at; });
    return out;
}

} // namespace halfstar::transcriber
