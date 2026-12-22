#include "Takes.h"
#include "AudioCuts.h"
#include "ClipEditing.h"

#include <algorithm>
#include <map>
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

// Where the passage begins in the file of a take
static int shiftOf(const Clip& c, int take) { return c.sung.empty() ? take * c.takeLength : c.sung[size_t(take)].shift; }
static bool hasTakes(const Clip& c) { return c.type == ClipType::Audio && c.takes > 1 && (c.takeLength > 0 || !c.sung.empty()); }
// Where the first take begins in the song: the same for all the clips of a passage
static int origin(const Clip& c) { return c.start - c.offset + shiftOf(c, c.take); }
static bool sameTakes(const Clip& a, const Clip& b) {
    if (a.takes != b.takes || a.sung.size() != b.sung.size() || origin(a) != origin(b)) return false;
    if (a.sung.empty()) return a.audioPath == b.audioPath && a.takeLength == b.takeLength;
    return std::equal(a.sung.begin(), a.sung.end(), b.sung.begin(), [](const SungTake& x, const SungTake& y) { return x.path == y.path && x.shift == y.shift; });
}

// Each take, as a file and a place in it
static std::vector<SungTake> apiece(const Clip& c) {
    std::vector<SungTake> all = c.sung;
    if (all.empty()) for (int i = 0; i < std::max(1, c.takes); ++i) all.push_back({ c.audioPath, i * c.takeLength, c.tempoSync, c.sourceBpm, c.voice, c.warp });
    all[size_t(c.take)].voice = c.voice;
    all[size_t(c.take)].warp = c.warp;
    return all;
}

// Puts a recording where it was made. What was there gives its place, and both have the takes of the
// two of them. melts: the joints. sound: how long the file is, in ticks
static int lay(Project& p, Clip c, bool melts, int sound) {
    constexpr size_t MOST = 64;
    const int track = c.track, from = c.start, to = c.start + c.length;
    const auto heard = [&](const Clip& o) { return o.track == track && o.type == ClipType::Audio && !o.muted; };
    clips::Ids around;
    std::map<int, int> lengths { { c.id, sound } };     // at least: what each of them can give to its joints
    for (const Clip& o : p.clips) {
        if (!heard(o) || o.start >= to || o.start + o.length <= from) continue;
        around.insert(o.id);
        if (hasTakes(o)) for (const Clip& other : p.clips) if (heard(other) && hasTakes(other) && sameTakes(o, other)) around.insert(other.id);
    }
    if (!around.empty()) {
        std::vector<SungTake> all;
        std::vector<bool> used;
        std::map<int, size_t> now;      // the take that each clip plays
        for (const int id : around) {
            const Clip& o = *p.clip(id);
            const int by = origin(c) - origin(o);
            const auto own = apiece(o);
            for (size_t i = 0; i < own.size(); ++i) {
                SungTake t = own[i];
                t.shift += by;
                size_t at = 0;
                while (at < all.size() && !(all[at].path == t.path && all[at].shift == t.shift)) ++at;
                if (at == all.size()) { all.push_back(std::move(t)); used.push_back(false); }
                if (int(i) == o.take) { now[id] = at; used[at] = true; }
            }
        }
        const auto fresh = apiece(c);
        // There is an end to it: the oldest ones that are not heard go
        for (size_t i = 0; i < all.size() && all.size() + fresh.size() > MOST;) {
            if (used[i]) { ++i; continue; }
            all.erase(all.begin() + long(i));
            used.erase(used.begin() + long(i));
            for (auto& [id, at] : now) if (at > i) --at;
        }
        c.take += int(all.size());
        all.insert(all.end(), fresh.begin(), fresh.end());
        c.sung = all;
        c.takes = int(all.size());
        c.takeLength = 0;
        for (const auto& [id, at] : now) {
            Clip& o = *p.clip(id);
            o.sung = all;
            o.takes = int(all.size());
            o.take = int(at);
            o.takeLength = 0;
        }
        clips::Ids gone;
        for (int id : clips::Ids(around)) {
            if (const Clip* o = p.clip(id); o->start >= to || o->start + o->length <= from) continue;
            const int most = p.clip(id)->offset + p.clip(id)->length;
            lengths[id] = most;
            if (p.clip(id)->start < from) id = clips::split(p, id, from);
            if (const Clip* o = p.clip(id); o && o->start + o->length > to) {
                const int after = clips::split(p, id, to);
                around.insert(after);
                lengths[after] = most;
            }
            if (id) gone.insert(id);
        }
        if (!gone.empty()) clips::remove(p, gone);
    }
    const int id = c.id;
    p.clips.push_back(std::move(c));
    around.insert(id);
    ++p.structureVersion;
    if (melts && around.size() > 1) cuts::crossfade(p, around, lengths);
    return id;
}

int punch(Project& p, int track, const Recording& r) {
    const int from = std::max(r.loopStart, r.start), to = std::min(r.loopEnd, r.start + int(r.length));
    if (to - from < TICKS_PER_STEP / 2) return 0;
    Clip c = whole(p, track, r);
    c.offset = from - r.start;
    c.start = from;
    c.length = to - from;
    return lay(p, std::move(c), false, int(r.length));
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
    return lay(p, std::move(c), true, int(r.length));
}

void choose(Clip& c, int take) {
    take = std::clamp(take, 0, std::max(0, c.takes - 1));
    if (take == c.take) return;
    const int by = shiftOf(c, take) - shiftOf(c, c.take);  // the same place in another pass
    if (!c.sung.empty()) {
        // What was corrected in a file stays with it
        SungTake& before = c.sung[size_t(c.take)];
        before.voice = std::move(c.voice);
        before.warp = std::move(c.warp);
        const SungTake& now = c.sung[size_t(take)];
        c.audioPath = now.path;
        c.tempoSync = now.tempoSync;
        c.sourceBpm = now.sourceBpm;
        c.voice = now.voice;
        c.warp = now.warp;
    }
    c.offset += by;
    if (c.type == ClipType::Audio) for (AutoPoint& p : c.points) p.tick += by;
    c.take = take;
}

const Part* Passage::at(int tick) const {
    for (const Part& part : parts) if (tick >= part.from && tick < part.to) return &part;
    return nullptr;
}

Passage passage(Project& p, int clip) {
    Passage out;
    const Clip* one = p.clip(clip);
    if (!one || !hasTakes(*one)) return out;
    for (const Clip& c : p.clips)
        if (c.track == one->track && hasTakes(c) && sameTakes(c, *one))
            out.parts.push_back({ c.start, c.start + c.length, c.take, c.id });
    std::stable_sort(out.parts.begin(), out.parts.end(), [](const Part& a, const Part& b) { return a.from < b.from; });
    // Clips that melt into one another: the joint is in the middle
    for (size_t i = 0; i + 1 < out.parts.size(); ++i) {
        Part &a = out.parts[i], &b = out.parts[i + 1];
        if (a.to > b.from) a.to = b.from = std::max(a.from, (b.from + a.to) / 2);
    }
    std::erase_if(out.parts, [](const Part& part) { return part.to <= part.from; });
    out.track = one->track;
    out.count = one->takes;
    out.from = out.parts.front().from;
    out.to = out.parts.back().to;
    return out;
}

int use(Project& p, int clip, int from, int to, int take, const std::function<int(const Clip&)>& soundLength) {
    const Passage was = passage(p, clip);
    if (was.parts.empty()) return 0;
    from = std::max(from, was.from);
    to = std::min(to, was.to);
    take = std::clamp(take, 0, was.count - 1);
    if (to <= from) return 0;

    // The clips as they are now, and the wide joints that somebody made
    std::map<int, Clip> before;
    std::map<int, int> joints;
    for (const Part& part : was.parts) before[part.clip] = *p.clip(part.clip);
    for (size_t i = 0; i + 1 < was.parts.size(); ++i) {
        const Clip &a = before[was.parts[i].clip], &b = before[was.parts[i + 1].clip];
        if (const int over = a.start + a.length - b.start; over > 0) joints[was.parts[i].to] = over;
    }

    // The settings of the new part are those of the clip that was heard the longest there
    Part made { from, to, take, 0 };
    int longest = -1;
    for (const Part& part : was.parts)
        if (const int here = std::min(to, part.to) - std::max(from, part.from); here > longest) { longest = here; made.clip = part.clip; }
    std::vector<Part> now;
    for (const Part& part : was.parts) {
        if (part.from < from) now.push_back({ part.from, std::min(part.to, from), part.take, part.clip });
        if (part.to > to) now.push_back({ std::max(part.from, to), part.to, part.take, part.clip });
    }
    now.push_back(made);
    std::stable_sort(now.begin(), now.end(), [](const Part& a, const Part& b) { return a.from < b.from; });
    const auto alike = [&](const Part& a, const Part& b) {
        const Clip &x = before[a.clip], &y = before[b.clip];
        return a.to == b.from && a.take == b.take && x.gain == y.gain && x.pitch == y.pitch && x.muted == y.muted && x.points.empty() && y.points.empty() && x.color == y.color && x.name == y.name;
    };
    for (size_t i = 0; i + 1 < now.size();) {
        if (alike(now[i], now[i + 1])) { now[i].to = now[i + 1].to; now.erase(now.begin() + long(i) + 1); }
        else ++i;
    }

    clips::Ids old, ids;
    for (const auto& [id, c] : before) old.insert(id);
    std::erase_if(p.clips, [&](const Clip& c) { return old.count(c.id) > 0; });
    std::map<int, int> lengths;
    int played = 0;
    for (size_t i = 0; i < now.size(); ++i) {
        const Part& part = now[i];
        const Clip& source = before[part.clip];
        Clip c = source;
        if (!old.erase(c.id)) c.id = p.newId();     // each one keeps its number, once
        choose(c, part.take);
        const auto wide = [&](int tick) { const auto it = joints.find(tick); return it == joints.end() ? 0 : it->second; };
        const bool follows = i > 0 && now[i - 1].to == part.from, followed = i + 1 < now.size() && now[i + 1].from == part.to;
        const int start = part.from - (follows ? wide(part.from) / 2 : 0);
        const int end = part.to + (followed ? wide(part.to) - wide(part.to) / 2 : 0);
        c.offset += start - source.start;
        c.start = start;
        c.length = end - start;
        if (follows || part.from != source.start) c.fadeIn = 0;
        if (followed || part.to != source.start + source.length) c.fadeOut = 0;
        if (part.from <= from && part.to >= to) played = c.id;
        ids.insert(c.id);
        lengths[c.id] = soundLength(c);
        p.clips.push_back(std::move(c));
    }
    ++p.structureVersion;
    cuts::crossfade(p, ids, lengths);
    return played;
}

int apart(Project& p, int clip, int take) {
    const Passage all = passage(p, clip);
    const Track* from = p.track(all.track);
    if (all.parts.empty() || !from) return 0;
    Clip c = *p.clip(all.parts.front().clip);
    const Track like = *from;
    Track& t = p.addTrack(TrackKind::Audio, InstrumentType::Sampler, QStringLiteral("%1, take %2").arg(like.name).arg(take + 1));
    t.volume = like.volume;
    t.output = like.output;
    choose(c, take);
    c.id = p.newId();
    c.track = t.id;
    c.length = all.to - c.start;
    c.fadeIn = c.fadeOut = 0;
    c.muted = false;
    const int id = t.id;
    p.clips.push_back(std::move(c));
    // Right after the one it comes from
    const auto it = std::find_if(p.tracks.begin(), p.tracks.end(), [&](const Track& x) { return x.id == all.track; });
    if (it + 1 != p.tracks.end() && (it + 1)->id != id) p.moveTrack(id, (it + 1)->id);
    ++p.structureVersion;
    return id;
}

} // namespace halfstar::takes
