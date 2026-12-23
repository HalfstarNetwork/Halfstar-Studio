#include "ClipEditing.h"
#include "Automation.h"
#include "Sampling.h"

#include <algorithm>
#include <cmath>
#include <map>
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
        automation::split(c->points, right.points, c->offset + cut);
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

double stretch(Project& p, const Clip& from, const Pattern* notes, int length, bool right) {
    Clip* c = p.clip(from.id);
    if (!c || from.length < 1) return 1;
    double k = std::clamp(double(length) / from.length, 0.25, 4.0);
    const auto scaled = [&](int v) { return int(std::lround(v * k)); };
    *c = from;
    if (from.type == ClipType::Audio) {
        // It follows the tempo from now on, as a loop made at another one would
        if (!c->tempoSync || c->sourceBpm <= 1) { c->sourceBpm = p.tempoAt(from.start); c->tempoSync = true; c->warp.clear(); }
        k = std::clamp(k, 20.5 / c->sourceBpm, 399 / c->sourceBpm);
        sampling::setClipTempo(*c, c->sourceBpm * k);
    } else {
        c->offset = scaled(from.offset);
        for (AutoPoint& a : c->points) a.tick = scaled(a.tick);
        if (Pattern* to = notes ? p.pattern(from.patternId) : nullptr) {
            to->length = std::max(1, scaled(notes->length));
            to->notes = notes->notes;
            for (Note& n : to->notes) { const int end = scaled(n.start + n.length); n.start = scaled(n.start); n.length = std::max(1, end - n.start); }
        }
    }
    c->length = std::max(1, scaled(from.length));
    if (right) {
        c->start = std::max(0, from.start + from.length - c->length);
        c->length = from.start + from.length - c->start;
    }
    return k;
}

void removeAndClose(Project& p, const Ids& ids) {
    // Each track on its own: the time that its clips covered is taken away, once where they overlap
    std::map<std::pair<int, QString>, std::vector<std::pair<int, int>>> gaps;
    const auto lane = [](const Clip& c) { return std::pair(c.track, c.type == ClipType::Automation ? c.paramId : QString()); };
    for (const int id : ids) if (const Clip* c = p.clip(id)) gaps[lane(*c)].push_back({ c->start, c->start + c->length });
    remove(p, ids);
    for (auto& [where, list] : gaps) {
        std::sort(list.begin(), list.end());
        std::vector<std::pair<int, int>> whole;
        for (const auto& g : list) if (!whole.empty() && g.first <= whole.back().second) whole.back().second = std::max(whole.back().second, g.second); else whole.push_back(g);
        for (Clip& c : p.clips) {
            if (lane(c) != where) continue;
            int by = 0;
            for (const auto& [from, to] : whole) if (c.start >= to) by += to - from; else if (c.start > from) by += c.start - from;
            c.start -= by;
        }
    }
}

void slip(Project& p, const Clip& from, int ticks, int most) {
    Clip* c = p.clip(from.id);
    if (!c) return;
    if (from.type == ClipType::Notes) {
        const Pattern* pat = p.pattern(from.patternId);
        const int period = pat ? std::max(TICKS_PER_STEP, pat->length) : TICKS_PER_BAR;
        c->offset = ((from.offset - ticks) % period + period) % period;
    } else if (from.type == ClipType::Audio) c->offset = std::clamp(from.offset - ticks, 0, std::max(from.offset, most - from.length));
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
            // (somebody else may have removed the track it comes from)
            if (across) c->track = target(o);
            else if (p.track(o.track)) c->track = o.track;
        }
    // On top of those they land on: the last clip is the one drawn over the others, and the automation heard
    std::stable_partition(p.clips.begin(), p.clips.end(), [&](const Clip& c) {
        return std::none_of(from.begin(), from.end(), [&](const Clip& o) { return o.id == c.id; });
    });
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
