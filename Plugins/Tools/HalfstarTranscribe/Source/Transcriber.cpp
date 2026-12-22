// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#include "Transcriber.h"
#include "audio/Voice.h"
#include "halfstar/kit/Dsp.h"

#include <algorithm>
#include <cmath>

namespace halfstar::transcriber {

std::vector<HeardNote> melody(const std::vector<float>& mono, float sampleRate) {
    float tuning = 0;
    std::vector<HeardNote> out;
    for (const voice::Sung& n : voice::notes(voice::contour(mono, sampleRate), &tuning)) out.push_back({ n.from, n.to, int(std::lround(n.pitch - tuning)), n.velocity });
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
