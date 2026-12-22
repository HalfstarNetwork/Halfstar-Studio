#include "Warp.h"
#include "audio/Sample.h"

#include <algorithm>
#include <cmath>

namespace halfstar::warp {

static double ticksPerSecond(const Clip& c) { return (c.sourceBpm > 1 ? c.sourceBpm : 120.0) * PPQ / 60.0; }

double secondsAt(const Clip& c, double tick) {
    const double rate = ticksPerSecond(c);
    WarpPoint before {};        // the beginning of the sound stays where it is
    for (const WarpPoint& p : c.warp) {
        if (tick < p.tick) return p.tick > before.tick ? before.in + (tick - before.tick) * (p.in - before.in) / (p.tick - before.tick) : before.in;
        before = p;
    }
    return before.in + (tick - before.tick) / rate;
}

double tickAt(const Clip& c, double seconds) {
    const double rate = ticksPerSecond(c);
    WarpPoint before {};
    for (const WarpPoint& p : c.warp) {
        if (seconds < p.in) return p.in > before.in ? before.tick + (seconds - before.in) * (p.tick - before.tick) / (p.in - before.in) : before.tick;
        before = p;
    }
    return before.tick + (seconds - before.in) * rate;
}

std::vector<double> onsets(const Sample& s) {
    // Loudness every 2.5 ms; something begins where it rises well above the 40 ms before
    const double rate = s.sampleRate;
    const int hop = std::max(16, int(rate * 0.0025)), count = s.frames() / hop;
    std::vector<float> e(static_cast<size_t>(std::max(0, count)));
    float loudest = 0;
    for (int i = 0; i < count; ++i) {
        float sum = 0;
        for (int k = i * hop; k < (i + 1) * hop; ++k) sum += s.left[size_t(k)] * s.left[size_t(k)] + s.right[size_t(k)] * s.right[size_t(k)];
        e[size_t(i)] = std::sqrt(sum / float(2 * hop));
        loudest = std::max(loudest, e[size_t(i)]);
    }
    std::vector<double> out;
    if (loudest < 1e-4f) return out;
    constexpr int PAST = 16, AHEAD = 4, GAP = 32;       // 40, 10 and 80 ms
    double sum = 0;
    int last = -GAP;
    for (int i = 0; i + AHEAD <= count; ++i) {
        const int had = std::min(i, PAST);
        const float before = had ? float(sum / had) : 0.f;
        float now = 0;
        for (int k = 0; k < AHEAD; ++k) now += e[size_t(i + k)] / AHEAD;
        if (now > loudest * 0.06f && now > before * 1.9f && i - last >= GAP) {
            // Exactly: where it first gets loud
            float peak = 0;
            const int from = i * hop, to = std::min(s.frames(), (i + 2 * AHEAD) * hop);
            for (int k = from; k < to; ++k) peak = std::max({ peak, std::abs(s.left[size_t(k)]), std::abs(s.right[size_t(k)]) });
            int at = from;
            while (at < to && std::max(std::abs(s.left[size_t(at)]), std::abs(s.right[size_t(at)])) < peak * 0.2f) ++at;
            out.push_back(at / rate);
            last = at / hop;
        }
        sum += e[size_t(i)];
        if (i >= PAST) sum -= e[size_t(i - PAST)];
    }
    return out;
}

bool tighten(Clip& c, const std::vector<double>& onsets, int grid, double strength, double projectBpm) {
    if (c.type != ClipType::Audio || grid <= 0) return false;
    if (!c.tempoSync) c.sourceBpm = projectBpm;     // it plays as it did, and can be stretched
    c.tempoSync = true;
    c.warp.clear();
    const double rate = ticksPerSecond(c);
    double before = 0;          // where the last one was
    for (const double at : onsets) {
        const double tick = at * rate, place = c.start - c.offset + tick;
        if (tick < c.offset - grid / 2.0 || tick > c.offset + c.length) continue;
        const int to = int(std::lround(tick + (std::round(place / grid) * grid - place) * strength));
        const int last = c.warp.empty() ? 0 : c.warp.back().tick;
        // Two on the same place, or a part squeezed too much: the second one follows the first
        if (to <= last || tick - before < 1 || (to - last) / (tick - before) < 0.5 || (to - last) / (tick - before) > 2) continue;
        c.warp.push_back({ at, to });
        before = tick;
    }
    return !c.warp.empty();
}

void move(Clip& c, size_t point, int tick) {
    if (point >= c.warp.size()) return;
    const double rate = ticksPerSecond(c);
    WarpPoint& p = c.warp[point];
    const WarpPoint before = point ? c.warp[point - 1] : WarpPoint {};
    double lo = before.tick + std::max(1.0, (p.in - before.in) * rate / 4), hi = before.tick + std::max(1.0, (p.in - before.in) * rate * 4);
    if (point + 1 < c.warp.size()) {
        const WarpPoint& next = c.warp[point + 1];
        lo = std::max(lo, next.tick - (next.in - p.in) * rate * 4);
        hi = std::min(hi, next.tick - std::max(1.0, (next.in - p.in) * rate / 4));
    }
    if (lo <= hi) p.tick = int(std::clamp(double(tick), std::ceil(lo), std::max(std::ceil(lo), std::floor(hi))));
}

void add(Clip& c, int tick) {
    if (tick < 1) return;
    for (const WarpPoint& p : c.warp) if (std::abs(p.tick - tick) < 2) return;
    const WarpPoint p { secondsAt(c, tick), tick };
    c.warp.insert(std::find_if(c.warp.begin(), c.warp.end(), [&](const WarpPoint& o) { return o.tick > tick; }), p);
}

void remove(Clip& c, size_t point) { if (point < c.warp.size()) c.warp.erase(c.warp.begin() + long(point)); }

} // namespace halfstar::warp
