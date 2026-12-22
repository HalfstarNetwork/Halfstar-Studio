#include "Live.h"

#include <algorithm>
#include <cmath>
#include <set>

namespace halfstar::live {

static bool plays(const Clip& c) { return (c.type == ClipType::Notes || c.type == ClipType::Audio) && !c.muted; }

int clipIn(const Project& p, int track, const Scene& s) {
    const Clip* best = nullptr;
    for (const Clip& c : p.clips) {
        if (!plays(c) || c.track != track || c.start >= s.end || c.start + c.length <= s.start) continue;
        if (!best || c.start < best->start) best = &c;
    }
    return best ? best->id : 0;
}

// Two scenes that sound the same are one
static std::vector<QString> content(const Project& p, const Scene& s) {
    std::vector<QString> out;
    for (const Track& t : p.tracks) {
        const int id = clipIn(p, t.id, s);
        if (!id) continue;
        const auto c = std::find_if(p.clips.begin(), p.clips.end(), [id](const Clip& o) { return o.id == id; });
        out.push_back(c->type == ClipType::Notes ? QStringLiteral("%1:%2:%3").arg(t.id).arg(c->patternId).arg(c->transpose) : QStringLiteral("%1:%2:%3").arg(t.id).arg(c->audioPath).arg(c->offset));
    }
    return out;
}

std::vector<Scene> scenes(const Project& p) {
    std::vector<Scene> out;
    const int end = p.songLengthTicks(), bar = p.meter.barTicks();
    if (end <= 0) return out;
    if (!p.markers.empty()) {
        for (size_t i = 0; i < p.markers.size(); ++i) {
            const int to = i + 1 < p.markers.size() ? p.markers[i + 1].tick : std::max(end, p.markers[i].tick + bar);
            out.push_back({ p.markers[i].name, p.markers[i].tick, to });
        }
        return out;
    }
    std::set<int> starts;
    for (const Clip& c : p.clips) if (plays(c)) { starts.insert(c.start / bar * bar); if (c.start + c.length < end) starts.insert((c.start + c.length) / bar * bar); }
    std::vector<QString> before;
    for (auto it = starts.begin(); it != starts.end() && out.size() < 64; ++it) {
        Scene s { {}, *it, std::next(it) != starts.end() ? *std::next(it) : end };
        const auto now = content(p, s);
        if (now.empty() || (!out.empty() && now == before)) { if (!out.empty()) out.back().end = s.end; continue; }
        before = now;
        s.name = QStringLiteral("Bar %1").arg(s.start / bar + 1);
        out.push_back(s);
    }
    return out;
}

QString clipParam(int clip) { return QStringLiteral("live/clip/%1").arg(clip); }
QString sceneParam(int tick) { return QStringLiteral("live/scene/%1").arg(tick); }
QString stopParam() { return QStringLiteral("live/stop/0"); }
bool isParam(const QString& param) { return param.startsWith(QLatin1String("live/")); }

QString paramLabel(const Project& p, const QString& param) {
    const QStringList at = param.split(QLatin1Char('/'));
    if (at.size() < 3 || at[0] != QLatin1String("live")) return {};
    const int n = at[2].toInt();
    if (at[1] == QLatin1String("stop")) return QStringLiteral("Live: stop all");
    if (at[1] == QLatin1String("scene")) {
        for (const Scene& s : scenes(p)) if (s.start == n) return QStringLiteral("Live: %1").arg(s.name);
        return QStringLiteral("Live: bar %1").arg(n / p.meter.barTicks() + 1);
    }
    const auto c = std::find_if(p.clips.begin(), p.clips.end(), [n](const Clip& o) { return o.id == n; });
    const Track* t = c != p.clips.end() ? p.track(c->track) : nullptr;
    return t ? QStringLiteral("Live: %1, bar %2").arg(c->name.isEmpty() ? t->name : c->name).arg(c->start / p.meter.barTicks() + 1) : QString();
}

int write(Project& p, const std::vector<Heard>& heard) {
    double first = 1e18;
    for (const Heard& h : heard) if (h.to > h.from) first = std::min(first, h.from);
    if (first > 1e17) return -1;
    const int bar = p.meter.barTicks(), at = p.songLengthTicks(), shift = at - int(first) / bar * bar;
    bool any = false;
    for (const Heard& h : heard) {
        const Clip* found = p.clip(h.clip);
        if (!found || h.to - h.from < 1 || p.clips.size() > 5000) continue;
        const Clip source = *found;
        const int from = int(std::lround(h.from)) + shift, to = int(std::lround(h.to)) + shift;
        // Notes repeat by themselves inside a clip; a sound has to be placed each time
        const int step = source.type == ClipType::Notes ? to - from : std::max(1, source.length);
        for (int start = from; start < to; start += step) {
            Clip c = source;
            c.id = p.newId();
            c.start = start;
            c.length = std::min(step, to - start);
            if (c.length < source.length && source.type == ClipType::Audio) c.fadeOut = 0;
            c.fadeIn = std::min(c.fadeIn, c.length);
            c.fadeOut = std::min(c.fadeOut, c.length - c.fadeIn);
            p.clips.push_back(c);
            any = true;
        }
    }
    if (!any) return -1;
    if (!p.markers.empty()) { p.markers.push_back({ at, QStringLiteral("Live take") }); p.sortMarkers(); }
    ++p.structureVersion;
    return at;
}

} // namespace halfstar::live
