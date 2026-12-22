#include "Automation.h"
#include "Modulation.h"

#include <algorithm>
#include <cmath>

namespace halfstar::automation {

float bend(float t, float curve) {
    const float a = curve * MAX_CURVE;
    if (std::abs(a) < 1e-3f) return t;
    return std::expm1(a * t) / std::expm1(a);
}

float curveThrough(float progress) {
    const float s = std::clamp(progress, 0.02f, 0.98f);
    return std::clamp(2.f * std::log((1.f - s) / s) / MAX_CURVE, -1.f, 1.f);
}

float valueAt(const std::vector<AutoPoint>& points, double tick) {
    if (points.empty()) return 0.5f;
    const auto next = std::upper_bound(points.begin(), points.end(), tick, [](double t, const AutoPoint& p) { return t < p.tick; });
    if (next == points.begin()) return points.front().value;
    const AutoPoint& a = *(next - 1);
    if (next == points.end() || a.hold) return a.value;
    const float t = float((tick - a.tick) / std::max(1, next->tick - a.tick));
    return a.value + (next->value - a.value) * bend(t, a.curve);
}

void split(std::vector<AutoPoint>& left, std::vector<AutoPoint>& right, int tick) {
    const std::vector<AutoPoint> all = std::move(left);
    left.clear();
    right.clear();
    AutoPoint cut { tick, valueAt(all, tick) };
    for (size_t i = 0; i < all.size(); ++i) {
        const AutoPoint& p = all[i];
        if (p.tick < tick) left.push_back(p);
        else if (p.tick > tick) right.push_back(p);
        else cut = p;
        // The segment that is cut: each part takes its share of the bend
        if (p.tick < tick && i + 1 < all.size() && all[i + 1].tick > tick) {
            const float share = float(tick - p.tick) / float(all[i + 1].tick - p.tick);
            left.back().curve = p.curve * share;
            cut.curve = p.curve * (1.f - share);
            cut.hold = p.hold;
        }
    }
    right.insert(right.begin(), cut);
    left.push_back({ tick, cut.value });
}

void apply(Project& p, double tick, bool curves, const Place& place) {
    auto& all = p.automated;
    // Place of a parameter in the list, added with the value it has now; -1 when it is gone
    const auto entry = [&](const QString& param) {
        auto it = std::find_if(all.begin(), all.end(), [&](const Project::Automated& a) { return a.param == param; });
        if (it == all.end()) {
            const ParamRef ref = resolveParam(p, param);
            if (!ref.valid()) return -1;
            all.push_back({ param, *ref.value, *ref.value, place ? place(param) : tick });
            it = all.end() - 1;
        }
        return int(it - all.begin());
    };
    for (auto& a : all) { a.clip = -1; a.before = -1; a.tick = place ? place(a.param) : tick; }
    for (int i = 0; curves && i < int(p.clips.size()); ++i) {
        const Clip& c = p.clips[size_t(i)];
        if (c.type != ClipType::Automation || c.muted || c.points.empty()) continue;
        const int at = entry(c.paramId);
        if (at < 0) continue;
        auto* it = &all[size_t(at)];
        const int end = c.start + c.length;
        if (it->tick >= c.start && it->tick < end) it->clip = i;
        else if (it->tick >= end && (it->before < 0 || end >= p.clips[size_t(it->before)].start + p.clips[size_t(it->before)].length)) it->before = i;
    }
    for (auto& a : all) {
        const ParamRef ref = resolveParam(p, a.param);
        if (!ref.valid() || p.heldParams.contains(a.param)) continue;
        if (*ref.value != a.last) a.resting = *ref.value;     // moved by hand meanwhile
        if (a.clip >= 0 || a.before >= 0) {
            const Clip& c = p.clips[size_t(a.clip >= 0 ? a.clip : a.before)];
            ref.setNorm(valueAt(c.points, (a.clip >= 0 ? a.tick - c.start : double(c.length)) + c.offset));
        } else {
            *ref.value = a.resting;
        }
    }
    modulation::apply(p, entry);      // on top of the curves
    for (auto& a : all) if (const ParamRef ref = resolveParam(p, a.param); ref.valid()) a.last = *ref.value;
}

void release(Project& p) {
    for (const auto& a : p.automated)
        if (const ParamRef ref = resolveParam(p, a.param); ref.valid() && *ref.value == a.last) *ref.value = a.resting;
    p.automated.clear();
}

} // namespace halfstar::automation
