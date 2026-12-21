#include "ClipEditing.h"

#include <algorithm>
#include <climits>
#include <map>

namespace halfstar::clips {

int split(Project& p, int id, int tick) {
    Clip* c = p.clip(id);
    if (!c || tick <= c->start || tick >= c->start + c->length) return 0;
    Clip right = *c;
    right.id = p.newId();
    const int cut = tick - c->start;
    right.start = tick;
    right.length = c->length - cut;
    right.offset = c->offset + cut;
    right.fadeIn = 0;
    c->fadeOut = 0;
    if (c->type == ClipType::Automation) {
        // both parts keep the curve: a point at the cut, with the value it had there
        const int at = c->offset + cut;
        float value = c->points.empty() ? 0.5f : c->points.back().value;
        for (size_t i = 0; i < c->points.size(); ++i)
            if (c->points[i].tick >= at) {
                if (i == 0) value = c->points[i].value;
                else {
                    const auto& a = c->points[i - 1];
                    const auto& b = c->points[i];
                    value = b.tick == a.tick ? b.value : a.value + (b.value - a.value) * float(at - a.tick) / float(b.tick - a.tick);
                }
                break;
            }
        std::vector<AutoPoint> l, r { { at, value } };
        for (const auto& pt : c->points) { if (pt.tick < at) l.push_back(pt); else if (pt.tick > at) r.push_back(pt); }
        l.push_back({ at, value });
        c->points = l;
        right.points = r;
    }
    c->length = cut;
    const int rightId = right.id;
    p.clips.push_back(std::move(right));
    return rightId;
}

Ids duplicate(Project& p, const Ids& ids, int by, bool linked) {
    Ids out;
    for (const int id : ids)
        if (const Clip* c = p.clip(id)) out.insert(p.duplicateClip(id, std::max(0, c->start + by), linked).id);
    return out;
}

void remove(Project& p, const Ids& ids) {
    std::erase_if(p.clips, [&](const Clip& c) { return ids.count(c.id) > 0; });
    p.removeUnusedPatterns();
}

std::pair<int, int> range(const Project& p, const Ids& ids) {
    int from = INT_MAX, to = 0;
    for (const Clip& c : p.clips) if (ids.count(c.id)) { from = std::min(from, c.start); to = std::max(to, c.start + c.length); }
    return from == INT_MAX ? std::pair(0, 0) : std::pair(from, to);
}

void move(Project& p, const std::vector<Clip>& from, int ticks, int rows) {
    for (const Clip& o : from) ticks = std::max(ticks, -o.start);
    auto target = [&](const Clip& o) {
        const int i = p.trackIndex(o.track) + rows;
        if (i < 0 || i >= int(p.tracks.size())) return 0;
        const Track* now = p.track(o.track);
        const Track& next = p.tracks[size_t(i)];
        return o.type != ClipType::Automation && now && next.kind == now->kind ? next.id : 0;
    };
    const bool across = rows != 0 && std::all_of(from.begin(), from.end(), [&](const Clip& o) { return target(o) != 0; });
    for (const Clip& o : from)
        if (Clip* c = p.clip(o.id)) {
            c->start = o.start + ticks;
            c->track = across ? target(o) : o.track;
        }
}

Clipboard copy(const Project& p, const Ids& ids) {
    Clipboard b;
    std::map<int, bool> seen;
    for (const Clip& c : p.clips) {
        if (!ids.count(c.id)) continue;
        b.clips.push_back(c);
        if (c.type != ClipType::Notes || seen[c.patternId]) continue;
        seen[c.patternId] = true;
        if (const Pattern* pat = p.pattern(c.patternId)) b.patterns.push_back(*pat);
    }
    b.start = range(p, ids).first;
    return b;
}

Ids paste(Project& p, const Clipboard& board, int at) {
    Ids out;
    std::map<int, int> patterns;   // id in the clipboard -> id in the project
    for (Clip c : board.clips) {
        const Track* t = p.track(c.track);
        if (!t || c.track == MASTER_ID) continue;
        if ((c.type == ClipType::Notes && !t->isInstrument()) || (c.type == ClipType::Audio && t->kind != TrackKind::Audio)) continue;
        if (c.type == ClipType::Automation && !resolveParam(p, c.paramId).valid()) continue;
        if (c.type == ClipType::Notes) {
            auto it = patterns.find(c.patternId);
            if (it == patterns.end()) {
                const auto src = std::find_if(board.patterns.begin(), board.patterns.end(), [&](const Pattern& x) { return x.id == c.patternId; });
                if (src == board.patterns.end()) continue;
                Pattern copy = *src;     // pasted clips are linked together, not to the original
                copy.id = p.newId();
                p.patterns.push_back(copy);
                it = patterns.emplace(c.patternId, copy.id).first;
            }
            c.patternId = it->second;
        }
        if (c.type == ClipType::Automation)
            if (Track* owner = p.track(c.track); owner && !owner->automation.contains(c.paramId)) owner->automation << c.paramId;
        c.id = p.newId();
        c.start = at + c.start - board.start;
        out.insert(c.id);
        p.clips.push_back(std::move(c));
    }
    ++p.structureVersion;
    return out;
}

} // namespace halfstar::clips
