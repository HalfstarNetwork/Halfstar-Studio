#include "Gestures.h"
#include "App.h"
#include "Automation.h"
#include "Groups.h"
#include "Modulation.h"

#include <QDateTime>
#include <algorithm>
#include <cmath>

namespace halfstar {

namespace automation {

void simplify(std::vector<AutoPoint>& points, float tolerance) {
    if (points.size() < 3) return;
    std::vector<bool> keep(points.size(), false);
    keep.front() = keep.back() = true;
    // The point that is the farthest from the line stays, then the same on both sides of it
    std::vector<std::pair<size_t, size_t>> parts { { 0, points.size() - 1 } };
    while (!parts.empty()) {
        const auto [a, b] = parts.back();
        parts.pop_back();
        float worst = tolerance;
        size_t at = 0;
        for (size_t i = a + 1; i < b; ++i) {
            const float t = points[b].tick > points[a].tick ? float(points[i].tick - points[a].tick) / float(points[b].tick - points[a].tick) : 0.f;
            const float off = std::abs(points[i].value - (points[a].value + (points[b].value - points[a].value) * t));
            if (off > worst) { worst = off; at = i; }
        }
        if (!at) continue;
        keep[at] = true;
        parts.push_back({ a, at });
        parts.push_back({ at, b });
    }
    std::vector<AutoPoint> out;
    for (size_t i = 0; i < points.size(); ++i) if (keep[i]) out.push_back(points[i]);
    points = std::move(out);
}

static bool isCurveOf(const Clip& c, const QString& param) { return c.type == ClipType::Automation && c.paramId == param; }

void write(Project& p, const QString& param, const std::vector<AutoPoint>& points, float before) {
    if (points.size() < 2) return;
    const int from = points.front().tick, to = std::max(points.back().tick, from + 1);
    const int trackId = param.section(QLatin1Char('/'), 1, 1).toInt();
    Track* track = p.track(trackId);
    if (!track) return;

    // The clip that is already there at the beginning takes everything
    int target = 0;
    for (const Clip& c : p.clips) if (isCurveOf(c, param) && !c.muted && from >= c.start && from < c.start + c.length) target = c.id;
    // Those that begin in the middle of the gesture lose that part
    std::vector<int> covered;
    for (Clip& c : p.clips) {
        if (!isCurveOf(c, param) || c.id == target || c.start < from || c.start >= to) continue;
        if (c.start + c.length <= to) { covered.push_back(c.id); continue; }
        std::vector<AutoPoint> rest;
        split(c.points, rest, to - c.start + c.offset);
        for (auto& a : rest) a.tick -= to - c.start + c.offset;
        c.points = std::move(rest);
        c.length -= to - c.start;
        c.start = to;
        c.offset = 0;
    }
    std::erase_if(p.clips, [&](const Clip& c) { return std::find(covered.begin(), covered.end(), c.id) != covered.end(); });

    const bool fresh = !target;
    if (fresh) {
        // Whole bars, without going over the neighbours
        Clip c;
        c.id = target = p.newId();
        c.type = ClipType::Automation;
        c.track = trackId;
        c.paramId = param;
        c.start = from / p.meter.barTicks() * p.meter.barTicks();
        int end = p.meter.roundUp(to);
        const Clip* previous = nullptr;
        for (const Clip& o : p.clips) {
            if (!isCurveOf(o, param)) continue;
            if (o.start < from) { c.start = std::max(c.start, std::min(from, o.start + o.length)); if (!previous || o.start > previous->start) previous = &o; }
            if (o.start >= to) end = std::min(end, o.start);
        }
        c.length = end - c.start;
        // Up to the gesture, what was heard there
        const float rest = previous ? valueAt(previous->points, previous->length + previous->offset) : before;
        c.points = { { 0, rest }, { c.length, rest } };
        p.clips.push_back(c);
    }
    Clip& c = *p.clip(target);
    const int shift = c.offset - c.start;           // from the song to the time of the clip
    const int a = from + shift, b = to + shift;
    std::vector<AutoPoint> left = c.points, middle, right;
    split(left, middle, a);
    const bool longer = to >= c.start + c.length;
    if (longer) c.length = to - c.start;
    right = c.points;
    std::vector<AutoPoint> gone;
    split(gone = right, right, b);
    c.points = std::move(left);
    for (AutoPoint q : points) { q.tick += shift; c.points.push_back(q); }
    // After the gesture, the curve that was there; a clip of its own keeps the last value to its end
    if (!longer && !fresh) c.points.insert(c.points.end(), right.begin(), right.end());
    if (!track->automation.contains(param)) track->automation << param;
}

} // namespace automation

Gestures& Gestures::instance() {
    static Gestures g;
    return g;
}

Gestures::Gestures() {
    m_timer.setInterval(40);
    connect(&m_timer, &QTimer::timeout, this, &Gestures::follow);
    connect(&App::get().engine(), &AudioEngine::transportChanged, this, [this] { if (!App::get().engine().isPlaying()) finishAll(); });
    connect(&App::get(), &App::projectReplaced, this, [this] { m_gestures.clear(); m_timer.stop(); });
}

void Gestures::setWriting(bool on) {
    if (on == m_writing) return;
    if (!on) finishAll();
    m_writing = on;
    emit writingChanged();
}

static bool jumped(int from, int to) { return to < from || to - from > TICKS_PER_BAR; }

static float resting(const Project& p, const QString& id, float now) {
    for (const auto& m : p.automated) if (m.param == id && now == m.last) return m.resting;
    return now;
}

// The volume or the pan of a track: those of the tracks that are picked with it
void Gestures::gather(const QString& id) {
    m_along = {};
    const QString what = id.section(QLatin1Char('/'), 2);
    if (!id.startsWith(QStringLiteral("tr/")) || (what != QStringLiteral("vol") && what != QStringLiteral("pan"))) return;
    auto& a = App::get();
    const int track = id.section(QLatin1Char('/'), 1, 1).toInt();
    const auto all = a.tracksWith(track);
    if (all.size() < 2) return;
    auto g = a.project().lock();
    Project& p = a.project();
    const ParamRef own = resolveParam(p, id);
    if (!own.valid()) return;
    m_along.lead = id;
    m_along.from = *own.value;
    for (const int other : all) {
        if (other == track) continue;
        // Through a group that moves too: once is enough
        const auto through = groups::parents(p, other), over = groups::parents(p, track);
        if (std::any_of(through.begin(), through.end(), [&](int x) { return std::find(all.begin(), all.end(), x) != all.end(); })) continue;
        if (std::find(over.begin(), over.end(), other) != over.end()) continue;
        const QString param = QStringLiteral("tr/%1/%2").arg(other).arg(what);
        if (const ParamRef r = resolveParam(p, param); r.valid()) m_along.others.push_back({ param, *r.value });
    }
}

void Gestures::set(const QString& id, float value, bool held, bool alone) {
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (alone) { setOne(id, value, held); return; }
    if (m_along.lead != id || (!m_along.held && now - m_along.last > 700)) gather(id);
    setOne(id, value, held);
    if (m_along.lead != id) return;
    m_along.held |= held;
    m_along.last = now;
    // Volumes keep the same number of decibels between them, pans the same distance
    const bool volume = id.endsWith(QStringLiteral("/vol"));
    for (const auto& [param, from] : m_along.others) {
        const float to = !volume ? std::clamp(from + value - m_along.from, -1.f, 1.f)
                       : m_along.from < 0.01f ? value : std::clamp(from * value / m_along.from, 0.f, 1.f);
        setOne(param, to, held);
        emit moved(param);
    }
}

void Gestures::release(const QString& id) {
    const auto others = m_along.lead == id ? std::exchange(m_along, {}).others : std::vector<std::pair<QString, float>>();
    releaseOne(id);
    for (const auto& [param, from] : others) releaseOne(param);
}

void Gestures::setOne(const QString& id, float value, bool held) {
    auto& a = App::get();
    auto g = a.project().lock();
    Project& p = a.project();
    const ParamRef ref = resolveParam(p, id);
    if (!ref.valid()) return;
    if (!m_writing || !a.engine().isPlaying() || a.engine().countingIn()) { modulation::setValue(p, id, value); return; }
    auto it = m_gestures.find(id);
    if (it == m_gestures.end()) {
        it = m_gestures.emplace(id, Gesture {}).first;
        it->second.before = resting(p, id, *ref.value);
        // A macro takes its settings along: they come back to rest with it
        if (const int n = modulation::macroOf(id); n >= 0)
            for (const auto& t : p.macros[size_t(n)].targets)
                if (const ParamRef other = resolveParam(p, t.param); other.valid()) it->second.others.push_back({ t.param, resting(p, t.param, *other.value) });
        p.heldParams << id;
        m_timer.start();
    }
    modulation::setValue(p, id, value);
    Gesture& gesture = it->second;
    gesture.held = held;
    gesture.last = QDateTime::currentMSecsSinceEpoch();
    const int tick = int(a.engine().positionOf(id));
    const float norm = ref.norm();
    if (!gesture.points.empty() && jumped(gesture.points.back().tick, tick)) wrap(id, gesture);
    if (!gesture.points.empty() && gesture.points.back().tick == tick) gesture.points.back().value = norm;
    else gesture.points.push_back({ tick, norm });
}

void Gestures::releaseOne(const QString& id) {
    const auto it = m_gestures.find(id);
    if (it == m_gestures.end()) return;
    auto& a = App::get();
    {
        auto g = a.project().lock();
        Project& p = a.project();
        const ParamRef ref = resolveParam(p, id);
        const int tick = int(a.engine().positionOf(id));
        if (ref.valid()) {
            auto& points = it->second.points;
            if (!points.empty() && tick > points.back().tick) points.push_back({ tick, points.back().value });
            write(id, it->second);
        }
        p.heldParams.removeAll(id);
        // Nothing was moved for good: everything still rests where it did before
        auto settings = std::move(it->second.others);
        settings.push_back({ id, it->second.before });
        for (const auto& [param, before] : settings) {
            const ParamRef r = resolveParam(p, param);
            if (!r.valid()) continue;
            std::erase_if(p.automated, [&](const auto& x) { return x.param == param; });
            if (a.engine().isPlaying()) p.automated.push_back({ param, before, *r.value });
            else *r.value = before;
        }
    }
    m_gestures.erase(it);
    if (m_gestures.empty()) m_timer.stop();
    a.notifyChanged(false);
    a.commit(QStringLiteral("Write automation"));
}

void Gestures::finishAll() {
    while (!m_gestures.empty()) release(QString(m_gestures.begin()->first));
}

// Points that only repeat where the hand stays are not needed, but a loop that starts again is
void Gestures::follow() {
    auto& a = App::get();
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    std::vector<QString> over;
    {
        auto g = a.project().lock();
        for (auto& [id, gesture] : m_gestures) {
            const int tick = int(a.engine().positionOf(id));
            if (!gesture.held && now - gesture.last > 500) { over.push_back(id); continue; }
            if (gesture.points.empty()) continue;
            const float value = gesture.points.back().value;
            if (jumped(gesture.points.back().tick, tick)) wrap(id, gesture);
            else if (gesture.points.size() > 1 && gesture.points[gesture.points.size() - 2].value == value) gesture.points.back().tick = tick;
            else if (tick > gesture.points.back().tick) gesture.points.push_back({ tick, value });
        }
    }
    for (const QString& id : over) release(id);
}

// The loop section starts again: what was done until its end is written, and goes on from its start
void Gestures::wrap(const QString& id, Gesture& g) {
    const Project& p = App::get().project();
    const float value = g.points.back().value;
    const int last = g.points.back().tick;
    const bool looped = p.looping && last <= p.loopEnd && p.loopEnd - last < PPQ;      // otherwise the user went elsewhere
    if (looped) g.points.push_back({ p.loopEnd, value });
    write(id, g);
    if (looped) g.points.push_back({ p.loopStart, value });
}

// The project is locked by the caller
void Gestures::write(const QString& id, Gesture& g) {
    Project& p = App::get().project();
    auto points = std::exchange(g.points, {});
    if (points.empty()) return;
    if (points.size() == 1) points.push_back({ points.front().tick + TICKS_PER_STEP / 4, points.front().value });
    automation::simplify(points, 0.004f);
    automation::write(p, id, points, resolveParam(p, id).valid() ? resolveParam(p, id).info.toNorm(g.before) : 0.f);
}

} // namespace halfstar
