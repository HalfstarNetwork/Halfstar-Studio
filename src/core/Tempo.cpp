#include "Tempo.h"
#include "Project.h"

#include <algorithm>
#include <cmath>

namespace halfstar {

// In a glide the tempo goes in a straight line from tick to tick, so a tick lasts 60 / (PPQ * bpm)
// seconds, and all of them a logarithm
static double lasts(double ticks, double bpm, double slope) {
    if (std::abs(slope * ticks) < 1e-9) return ticks * 60.0 / (PPQ * bpm);
    return 60.0 / PPQ / slope * std::log1p(slope * ticks / bpm);
}

TempoMap::TempoMap(double bpm, const std::vector<TempoPoint>& points) {
    const auto valid = [](double v) { return std::clamp(v, MIN_BPM, MAX_BPM); };
    m_parts.push_back({ 0, 0, valid(bpm), 0 });
    for (size_t i = 0; i < points.size(); ++i) {
        const TempoPoint& p = points[i];
        double slope = 0;
        if (p.glide && i + 1 < points.size() && points[i + 1].tick > p.tick) slope = (valid(points[i + 1].bpm) - valid(p.bpm)) / (points[i + 1].tick - p.tick);
        const Part& before = m_parts.back();
        const Part next { double(p.tick), before.seconds + lasts(p.tick - before.tick, before.bpm, before.slope), valid(p.bpm), slope };
        if (p.tick <= 0) m_parts.back() = { 0, 0, next.bpm, slope };
        else m_parts.push_back(next);
    }
}

const TempoMap::Part& TempoMap::partAt(double tick) const {
    const auto next = std::upper_bound(m_parts.begin() + 1, m_parts.end(), tick, [](double t, const Part& p) { return t < p.tick; });
    return *std::prev(next);
}

bool TempoMap::steady(double from, double to) const {
    const Part& a = partAt(from);
    return &a == &partAt(to) && a.slope == 0;
}

// Before the song: the tempo it begins with
double TempoMap::bpmAt(double tick) const {
    const Part& p = partAt(tick);
    return p.bpm + p.slope * std::max(0.0, tick - p.tick);
}

double TempoMap::secondsAt(double tick) const {
    const Part& p = partAt(tick);
    return p.seconds + lasts(tick - p.tick, p.bpm, tick < p.tick ? 0 : p.slope);
}

double TempoMap::tickAt(double seconds) const {
    const Part& p = *std::prev(std::upper_bound(m_parts.begin() + 1, m_parts.end(), seconds, [](double t, const Part& o) { return t < o.seconds; }));
    const double s = seconds - p.seconds;
    if (p.slope == 0 || s < 0) return p.tick + s * PPQ * p.bpm / 60.0;
    return p.tick + p.bpm / p.slope * std::expm1(s * p.slope * PPQ / 60.0);
}

} // namespace halfstar
