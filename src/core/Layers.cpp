#include "Layers.h"

#include <algorithm>
#include <map>

namespace halfstar::layers {

int source(const Project& p, int id) {
    const Track* t = id > 0 ? p.track(id) : nullptr;
    return t && t->isInstrument() ? t->notesFrom : 0;
}

std::vector<int> of(const Project& p, int id) {
    std::vector<int> out;
    if (id > 0) for (const Track& t : p.tracks) if (t.isInstrument() && t.notesFrom == id) out.push_back(t.id);
    return out;
}

bool canFollow(const Project& p, int id, int from) {
    const Track* t = id > 0 ? p.track(id) : nullptr;
    const Track* s = from > 0 ? p.track(from) : nullptr;
    return t && s && t != s && t->isInstrument() && s->isInstrument() && !s->notesFrom;
}

bool follow(Project& p, int id, int from) {
    Track* t = id > 0 ? p.track(id) : nullptr;
    if (!t || t->notesFrom == from || (from && !canFollow(p, id, from))) return false;
    if (from) for (const int l : of(p, id)) p.track(l)->notesFrom = from;
    t->notesFrom = from;
    ++p.structureVersion;
    return true;
}

int takeNotes(Project& p, int id, bool linked) {
    const int from = source(p, id);
    if (!from) return 0;
    std::vector<Clip> copies;
    std::map<int, int> made;        // clips that shared their notes still do
    for (const Clip& c : p.clips) {
        if (c.track != from || c.type != ClipType::Notes) continue;
        Clip copy = c;
        copy.id = p.newId();
        copy.track = id;
        copy.color = {};
        if (!linked) {
            auto [it, fresh] = made.try_emplace(c.patternId, 0);
            if (fresh) {
                const Pattern* notes = p.pattern(c.patternId);
                if (!notes) { made.erase(it); continue; }
                Pattern own = *notes;
                it->second = own.id = p.newId();
                p.patterns.push_back(std::move(own));
            }
            copy.patternId = it->second;
        }
        copies.push_back(std::move(copy));
    }
    p.clips.insert(p.clips.end(), copies.begin(), copies.end());
    p.track(id)->notesFrom = 0;
    ++p.structureVersion;
    return int(copies.size());
}

int add(Project& p, int id, InstrumentType type, const QString& name) {
    const Track* t = id > 0 ? p.track(id) : nullptr;
    if (!t || !t->isInstrument()) return 0;
    const int from = t->notesFrom ? t->notesFrom : id, output = t->output;
    int last = p.trackIndex(from);
    for (const int l : of(p, from)) if (p.trackIndex(l) == last + 1) ++last;
    const int before = last + 1 < int(p.tracks.size()) ? p.tracks[size_t(last) + 1].id : 0;
    Track& made = p.addTrack(TrackKind::Instrument, type, name);
    const int layer = made.id;
    made.notesFrom = from;
    made.output = output;           // in the same group
    if (before) p.moveTrack(layer, before);
    ++p.structureVersion;
    return layer;
}

void repair(Project& p) {
    for (Track& t : p.tracks) if (t.notesFrom && !canFollow(p, t.id, t.notesFrom)) t.notesFrom = 0;
}

} // namespace halfstar::layers
