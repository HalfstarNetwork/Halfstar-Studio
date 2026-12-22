#include "KeyChange.h"
#include "core/Arranging.h"
#include "core/ClipEditing.h"
#include "core/NoteEffects.h"
#include "core/Pads.h"
#include "core/Section.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace halfstar::keychange {

static int mod12(int n) { return ((n % 12) + 12) % 12; }

// The notes of a scale, in semitones above its root
static std::vector<int> stepsOf(ScaleType s) {
    std::vector<int> out;
    for (int k = 0; k < 12; ++k) if (noteInScale(k, 0, s)) out.push_back(k);
    return out;
}

bool canBecome(ScaleType from, ScaleType to) {
    return from != ScaleType::None && to != ScaleType::None && stepsOf(from).size() == stepsOf(to).size();
}

bool melodic(const Track& t) {
    if (t.kind == TrackKind::Bus || pads::is(t)) return false;
    if (t.type == InstrumentType::Sampler && t.isInstrument() && t.params.size() > size_t(SamplerP::Slices) && t.params[SamplerP::Slices] >= 0.5f) return false;
    const QString role = arranging::drumRole(t);
    return role.isEmpty() || role == QLatin1String("bass");
}

int moved(int key, int by, int root, ScaleType from, ScaleType to) {
    int out = key;
    if (from != to && canBecome(from, to)) {
        const auto a = stepsOf(from), b = stepsOf(to);
        const int above = mod12(key - root);
        size_t degree = 0;
        while (degree + 1 < a.size() && a[degree + 1] <= above) ++degree;
        out += b[degree] - a[degree];
    }
    out += by;
    // At the ends of the keyboard, the same note in the next octave
    while (out > 127) out -= 12;
    while (out < 0) out += 12;
    return out;
}

// Effects that hold a key: those that had the one of the song take the new one
static void retune(const std::vector<ParamInfo>& infos, std::vector<float>& params, int root, ScaleType scale, int newRoot, ScaleType newScale) {
    for (size_t i = 0; i < infos.size() && i < params.size(); ++i) {
        const ParamInfo& info = infos[i];
        const int now = int(std::lround(params[i]));
        if (info.name == QLatin1String("Key") && info.choices.size() == 12 && now == root) params[i] = float(newRoot);
        // In note effects, the first choice is the key of the song, that is followed anyway
        if (info.name == QLatin1String("Key") && info.choices.size() == 13 && now == root + 1) params[i] = float(newRoot + 1);
        if (info.name == QLatin1String("Scale") && scale != newScale && now < info.choices.size() && info.choices[now] == scaleName(scale))
            if (const int to = int(info.choices.indexOf(scaleName(newScale))); to >= 0) params[i] = float(to);
    }
}

bool apply(Project& p, const Change& c) {
    const ScaleType scale = !c.section && canBecome(p.scale, c.scale) ? c.scale : p.scale;
    if ((!c.by && scale == p.scale) || c.tracks.empty()) return false;

    if (c.section) {        // clips keep their notes, linked to those of the rest of the song, and are heard higher
        const int from = p.loopStart, to = from + section::length(p);
        std::vector<int> ids;
        for (const Clip& x : p.clips) if (c.tracks.count(x.track) && x.type != ClipType::Automation && x.start < to && x.start + x.length > from) ids.push_back(x.id);
        for (int& id : ids) { if (const int right = clips::split(p, id, from)) id = right; clips::split(p, id, to); }
        for (const int id : ids) if (Clip* x = p.clip(id)) {
            if (x->type == ClipType::Notes) x->transpose = std::clamp(x->transpose + c.by, -48, 48);
            else x->pitch = std::clamp(x->pitch + float(c.by), -24.f, 24.f);
        }
        ++p.structureVersion;
        return !ids.empty();
    }

    // What moves is written in new patterns: the old ones may also be played by a track that stays, or by a
    // clip that is transposed and falls elsewhere in the scale. Linked clips stay linked
    std::map<std::pair<int, int>, int> done;        // pattern and transposition: the pattern that moved
    for (Clip& x : p.clips) {
        if (!c.tracks.count(x.track)) continue;
        if (x.type == ClipType::Audio) x.pitch = std::clamp(x.pitch + float(c.by), -24.f, 24.f);
        if (x.type != ClipType::Notes) continue;
        const std::pair which(x.patternId, scale == p.scale ? 0 : x.transpose);
        if (const auto it = done.find(which); it != done.end()) { x.patternId = it->second; continue; }
        const Pattern* pat = p.pattern(x.patternId);
        if (!pat) continue;
        Pattern now = *pat;
        for (Note& n : now.notes) n.key = std::clamp(moved(n.key + which.second, c.by, p.scaleRoot, p.scale, scale) - which.second, 0, 127);
        now.id = p.newId();
        done[which] = now.id;
        x.patternId = now.id;
        p.patterns.push_back(std::move(now));
    }
    p.removeUnusedPatterns();
    const int root = mod12(p.scaleRoot + c.by);
    const auto effects = [&](std::vector<EffectSlot>& list) {
        for (EffectSlot& e : list) for (auto* params : { &e.params, &e.other }) retune(effectParams(e.type), *params, p.scaleRoot, p.scale, root, scale);
    };
    for (Track& t : p.tracks) {
        effects(t.effects);
        for (NoteSlot& n : t.noteEffects) retune(notefx::paramsOf(n.type), n.params, p.scaleRoot, p.scale, root, scale);
    }
    effects(p.master.effects);
    for (Mix& m : p.mixes) for (MixStrip& s : m.strips) effects(s.effects);
    if (!p.tuning.steps.empty()) p.tuning.root = mod12(p.tuning.root + c.by);   // the same intervals from the new first note
    p.scaleRoot = root;
    p.scale = scale;
    ++p.structureVersion;
    return true;
}

} // namespace halfstar::keychange
