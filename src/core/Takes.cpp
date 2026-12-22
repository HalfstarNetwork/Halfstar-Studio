#include "Takes.h"
#include "ClipEditing.h"

#include <algorithm>
#include <cmath>

namespace halfstar::takes {

static Clip whole(Project& p, int track, const Recording& r) {
    Clip c;
    c.id = p.newId();
    c.type = ClipType::Audio;
    c.track = track;
    c.start = r.start;
    c.length = std::max(1, int(r.length));
    c.audioPath = r.path;
    c.tempoSync = true;             // at this tempo: the same sound; if the tempo changes, it follows
    c.sourceBpm = p.tempoAt(r.start);
    // Sung over a change of tempo: it is right as it is
    if (!p.tempoMap().steady(r.start, r.start + r.length)) c.tempoSync = false;
    return c;
}

int punch(Project& p, int track, const Recording& r) {
    const int from = std::max(r.loopStart, r.start), to = std::min(r.loopEnd, r.start + int(r.length));
    if (to - from < TICKS_PER_STEP / 2) return 0;
    std::vector<int> there;
    for (const Clip& c : p.clips) if (c.track == track && c.type == ClipType::Audio && c.start < to && c.start + c.length > from) there.push_back(c.id);
    clips::Ids gone;
    for (int id : there) {
        if (const Clip* c = p.clip(id); c->start < from) id = clips::split(p, id, from);
        if (const Clip* c = p.clip(id); c && c->start + c->length > to) clips::split(p, id, to);
        if (id) gone.insert(id);
    }
    if (!gone.empty()) clips::remove(p, gone);
    Clip c = whole(p, track, r);
    c.offset = from - r.start;
    c.start = from;
    c.length = to - from;
    p.clips.push_back(c);
    ++p.structureVersion;
    return c.id;
}

int place(Project& p, int track, const Recording& r) {
    Clip c = whole(p, track, r);
    const int section = r.loopEnd - r.loopStart;
    if (r.wraps > 0 && section > 0) {
        // Passes counted from the start of the section, the first one may have begun later
        const int skipped = std::clamp(r.start - r.loopStart, 0, section);
        const double all = skipped + r.length;
        c.takes = std::max(1, int(std::ceil(all / section)));
        // A last pass stopped at once is no take
        if (c.takes > 1 && all - (c.takes - 1) * double(section) < section * 0.1) --c.takes;
        c.takeLength = section;
        c.start = r.loopStart;
        c.length = section;
        c.offset = -skipped;
        // The one to hear first: the last that is (nearly) whole
        const bool entire = all >= (c.takes - 0.25) * section;
        choose(c, entire || c.takes == 1 ? c.takes - 1 : c.takes - 2);
    }
    p.clips.push_back(c);
    ++p.structureVersion;
    return c.id;
}

void choose(Clip& c, int take) {
    take = std::clamp(take, 0, std::max(0, c.takes - 1));
    const int by = (take - c.take) * c.takeLength;  // the same place in another pass
    c.offset += by;
    if (c.type == ClipType::Audio) for (AutoPoint& p : c.points) p.tick += by;
    c.take = take;
}

} // namespace halfstar::takes
