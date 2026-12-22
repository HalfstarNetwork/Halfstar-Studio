#include "ClipTiming.h"
#include "audio/SampleAnalysis.h"

#include <QHash>
#include <algorithm>
#include <cmath>
#include <mutex>
#include <set>

namespace halfstar::timing {

namespace {
std::mutex mutex;
QHash<QString, std::vector<double>> heard;

double ticksPerSecond(const Clip& c) { return c.sourceBpm * PPQ / 60.0; }

// Straight lines between the knots, and the same shift before the first and after the last one
double cross(const std::vector<Knot>& knots, double x, double Knot::*from, double Knot::*to) {
    if (knots.empty()) return x;
    const auto next = std::upper_bound(knots.begin(), knots.end(), x, [&](double v, const Knot& k) { return v < k.*from; });
    if (next == knots.begin()) return x + knots.front().*to - knots.front().*from;
    const Knot& a = *(next - 1);
    if (next == knots.end()) return x + a.*to - a.*from;
    return a.*to + (x - a.*from) * ((*next).*to - a.*to) / ((*next).*from - a.*from);
}
} // namespace

std::vector<double> knownHits(const QString& path) {
    std::lock_guard g(mutex);
    return heard.value(path);
}

std::vector<double> hits(const QString& path) {
    {
        std::lock_guard g(mutex);
        if (const auto it = heard.constFind(path); it != heard.constEnd()) return *it;
    }
    const SamplePtr s = SampleCache::instance().get(path);
    if (!s) return {};
    const auto found = analysis::hits(*s);
    std::lock_guard g(mutex);
    return heard[path] = found;
}

bool isQuantized(const Clip& c) { return c.type == ClipType::Audio && c.quantize > 0 && c.quantizeAmount > 0 && c.tempoSync && c.sourceBpm > 1; }

std::vector<Knot> knots(const Clip& c, const std::vector<double>& hits) {
    if (!isQuantized(c) || hits.empty()) return {};
    const double grid = c.quantize, origin = c.start - c.offset;
    std::vector<Knot> out { { 0, 0 } };
    for (const double second : hits) {
        const double natural = second * ticksPerSecond(c), at = origin + natural;
        const double played = natural + (std::round(at / grid) * grid - at) * std::clamp(double(c.quantizeAmount), 0.0, 1.0);
        // Two hits do not go to the same place, and a sound is not crushed. Before the first one there
        // is mostly silence: it may shrink more
        const double before = natural - out.back().natural, after = played - out.back().played;
        if (before < 1 || after < std::max(1.0, before * (out.size() == 1 ? 0.05 : 0.4))) continue;
        out.push_back({ natural, played });
    }
    return out.size() > 1 ? out : std::vector<Knot>();
}

double naturalOf(const std::vector<Knot>& k, double played) { return cross(k, played, &Knot::played, &Knot::natural); }
double playedOf(const std::vector<Knot>& k, double natural) { return cross(k, natural, &Knot::natural, &Knot::played); }

std::vector<SampleCache::Place> stretch(const Clip& c, const TempoMap& map, const std::vector<TempoPoint>& tempos, const std::vector<double>& hits) {
    if (!c.tempoSync || c.sourceBpm <= 1) return {};
    const double from = c.start - c.offset, to = std::max(from + 1.0, double(c.start + c.length));     // from the first tick of the sound
    const auto moved = knots(c, hits);
    if (moved.empty() && map.steady(from, to)) return {};
    std::set<double> ticks { from, to };
    for (const Knot& k : moved) ticks.insert(from + k.played);
    if (!moved.empty()) ticks.insert(from + moved.back().played + PPQ);     // after the last hit: at its own speed again
    for (size_t i = 0; i < tempos.size(); ++i) {
        const TempoPoint& t = tempos[i];
        const double end = t.glide && i + 1 < tempos.size() ? tempos[i + 1].tick : t.tick;
        for (double at = t.tick; at <= end; at += PPQ / 4) if (at > from && at < to) ticks.insert(at);
    }
    std::vector<SampleCache::Place> out;
    for (const double at : ticks) out.push_back({ map.secondsBetween(from, at), naturalOf(moved, at - from) / ticksPerSecond(c) });
    return out;
}

} // namespace halfstar::timing
