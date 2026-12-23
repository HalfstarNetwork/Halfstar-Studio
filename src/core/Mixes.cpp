#include "Mixes.h"
#include "Automation.h"

#include <algorithm>

namespace halfstar::mixes {

static MixStrip stripOf(const Track& t) { return { t.id, t.volume, t.pan, t.muted, t.sends, t.effects }; }

static std::vector<MixStrip> capture(const Project& p) {
    // While the song plays, automation moves some of it: the resting values are kept
    Project copy;
    p.copyTo(copy, false);
    std::vector<MixStrip> out { stripOf(copy.master) };
    for (const Track& t : copy.tracks) out.push_back(stripOf(t));
    return out;
}

static Mix* get(Project& p, int id) {
    const auto it = std::find_if(p.mixes.begin(), p.mixes.end(), [id](const Mix& m) { return m.id == id; });
    return it == p.mixes.end() ? nullptr : &*it;
}

const Mix* find(const Project& p, int id) { return get(const_cast<Project&>(p), id); }

static QString freeName(const Project& p) {
    for (int n = 1;; ++n) {
        const QString name = QStringLiteral("Mix %1").arg(n);
        if (std::none_of(p.mixes.begin(), p.mixes.end(), [&](const Mix& m) { return m.name.compare(name, Qt::CaseInsensitive) == 0; })) return name;
    }
}

int add(Project& p) {
    const auto now = capture(p);
    if (Mix* m = get(p, p.mix)) m->strips = now;
    else p.mixes.push_back({ p.newId(), freeName(p), now });
    p.mixes.push_back({ p.newId(), freeName(p), now });
    return p.mix = p.mixes.back().id;
}

static void apply(Project& p, const Mix& m) {
    automation::release(p);         // what moves takes its new resting value
    p.automated.clear();
    for (const MixStrip& s : m.strips) {
        Track* t = p.track(s.track);
        if (!t) continue;
        t->volume = s.volume;
        t->pan = s.pan;
        t->muted = s.muted;
        t->sends = s.sends;
        std::vector<EffectSlot> effects = s.effects;
        for (EffectSlot& e : t->effects) {
            if (std::any_of(s.effects.begin(), s.effects.end(), [&](const EffectSlot& o) { return o.uid == e.uid; }) || effects.size() >= size_t(MAX_EFFECTS_PER_TRACK)) continue;
            e.bypass = true;
            effects.push_back(std::move(e));
        }
        t->effects = std::move(effects);
    }
    p.mix = m.id;
    p.cutCircles();                 // a send of that time, and where a bus goes now
    p.pruneLinks();
    ++p.structureVersion;
}

bool go(Project& p, int id) {
    const Mix* to = get(p, id);
    if (!to || id == p.mix) return false;
    if (Mix* left = get(p, p.mix)) left->strips = capture(p);
    apply(p, *to);
    return true;
}

void rename(Project& p, int id, const QString& name) {
    if (Mix* m = get(p, id); m && !name.trimmed().isEmpty()) m->name = name.trimmed();
}

bool remove(Project& p, int id) {
    const auto it = std::find_if(p.mixes.begin(), p.mixes.end(), [id](const Mix& m) { return m.id == id; });
    if (it == p.mixes.end()) return false;
    const size_t at = size_t(it - p.mixes.begin());
    p.mixes.erase(it);
    if (p.mix == id && !p.mixes.empty()) apply(p, Mix(p.mixes[std::min(at, p.mixes.size() - 1)]));
    if (p.mixes.size() < 2) { p.mixes.clear(); p.mix = 0; }
    return true;
}

std::map<int, QByteArray> pluginStates(const Mix& m) {
    std::map<int, QByteArray> out;
    for (const MixStrip& s : m.strips) for (const EffectSlot& e : s.effects) if (e.type == EffectType::Vst3) out[e.uid] = e.pluginState;
    return out;
}

} // namespace halfstar::mixes
