#include "Groups.h"

#include <algorithm>

namespace halfstar::groups {

static bool isGroup(const Project& p, int id) {
    const Track* t = id > 0 ? p.track(id) : nullptr;
    return t && t->group && t->kind == TrackKind::Bus;
}

int groupOf(const Project& p, int id) {
    const Track* t = id > 0 ? p.track(id) : nullptr;
    return t && isGroup(p, t->output) ? t->output : 0;
}

std::vector<int> parents(const Project& p, int id) {
    std::vector<int> out;
    for (int g = groupOf(p, id); g && out.size() < 8; g = groupOf(p, g)) out.insert(out.begin(), g);
    return out;
}

static bool within(const Project& p, int id, int group) {
    const auto up = parents(p, id);
    return std::find(up.begin(), up.end(), group) != up.end();
}

// What a track plays goes through another one, group or not
static bool reaches(const Project& p, int id, int through) {
    int hops = 0;
    for (const Track* t = p.track(id); t && t->output > 0 && hops < 64; t = p.track(t->output), ++hops) if (t->output == through) return true;
    return false;
}

std::vector<int> members(const Project& p, int group) {
    std::vector<int> out;
    for (const Track& t : p.tracks) if (within(p, t.id, group)) out.push_back(t.id);
    return out;
}

bool hidden(const Project& p, int id) {
    const auto up = parents(p, id);
    return std::any_of(up.begin(), up.end(), [&](int g) { return p.track(g)->folded; });
}

// The track after the last one of a group (0: the group ends the list)
static int after(const Project& p, int group) {
    int last = p.trackIndex(group);
    for (const int id : members(p, group)) last = std::max(last, p.trackIndex(id));
    return last + 1 < int(p.tracks.size()) ? p.tracks[size_t(last) + 1].id : 0;
}

// The track and all it contains, one after the other
static void moveWhole(Project& p, int id, int before) {
    const auto inside = members(p, id);
    if (before == id || std::find(inside.begin(), inside.end(), before) != inside.end()) return;
    p.moveTrack(id, before);
    for (const int m : inside) p.moveTrack(m, before);
}

// A track that goes to a bus of the user's choice, or nowhere, keeps going there
static bool follows(const Project& p, int id) {
    const int out = p.track(id)->output;
    return out == MASTER_ID || isGroup(p, out);
}

int create(Project& p, const std::vector<int>& wanted, const QString& name) {
    std::vector<int> tracks;
    for (const Track& t : p.tracks) if (std::find(wanted.begin(), wanted.end(), t.id) != wanted.end()) tracks.push_back(t.id);
    // What is inside another one that is grouped too comes with it
    std::erase_if(tracks, [&](int id) { return std::any_of(tracks.begin(), tracks.end(), [&](int o) { return o != id && within(p, id, o); }); });
    if (tracks.empty()) return 0;
    const int first = tracks.front(), outer = groupOf(p, first);
    Track& t = p.addTrack(TrackKind::Bus, InstrumentType::Sampler, name);
    const int id = t.id;
    t.group = true;
    t.output = outer ? outer : MASTER_ID;
    t.color = p.track(first)->color;
    p.moveTrack(id, first);
    for (const int m : tracks) join(p, m, id);
    return id;
}

void join(Project& p, int id, int group) {
    if (id == group || !p.track(id) || !isGroup(p, group) || reaches(p, group, id)) return;
    if (groupOf(p, id) != group) {
        const int before = after(p, group);
        if (before != id) moveWhole(p, id, before);
        p.track(id)->output = group;
    }
    ++p.structureVersion;
}

void leave(Project& p, int id) {
    const int group = groupOf(p, id);
    if (!group) return;
    moveWhole(p, id, after(p, group));
    p.track(id)->output = p.track(group)->output;
    ++p.structureVersion;
}

void dissolve(Project& p, int group) {
    if (!isGroup(p, group)) return;
    const int out = p.track(group)->output;
    for (Track& t : p.tracks) if (t.output == group) t.output = out;
    p.removeTrack(group);
}

void move(Project& p, int id, int before) {
    if (!p.track(id) || id == before) return;
    moveWhole(p, id, before);
    if (!follows(p, id)) return;
    // Its neighbours, without what it contains
    const auto inside = members(p, id);
    const int at = p.trackIndex(id), next = at + int(inside.size()) + 1;
    const int above = at > 0 ? p.tracks[size_t(at) - 1].id : 0, below = next < int(p.tracks.size()) ? p.tracks[size_t(next)].id : 0;
    const int own = groupOf(p, id);
    int group = 0;
    if (isGroup(p, above) && !p.track(above)->folded) group = above;        // just under its name
    else if (above) {
        // The closest group that goes on after it, or the one it was in already
        auto up = parents(p, above);
        for (auto it = up.rbegin(); it != up.rend() && !group; ++it) if (*it == own || within(p, below, *it)) group = *it;
    }
    if (group == id || (group && reaches(p, group, id))) return;
    p.track(id)->output = group ? group : MASTER_ID;
    ++p.structureVersion;
}

} // namespace halfstar::groups
