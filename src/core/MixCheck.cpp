#include "MixCheck.h"
#include "App.h"
#include "Params.h"
#include "PluginManager.h"

#include <algorithm>
#include <cmath>

namespace halfstar::mixcheck {

using roughmix::Role;

static QString db(float v) { return QStringLiteral("%1 dB").arg(double(v), 0, 'f', 1); }
static float power(float lufs) { return std::pow(10.f, lufs / 10); }

std::vector<Finding> look(const std::vector<Heard>& tracks, bool limited) {
    std::vector<Finding> out;
    if (tracks.empty()) return out;
    const Heard& master = tracks.front();
    const float peak = master.sound.loudness.truePeak(), loud = master.sound.loudness.integrated();
    if (peak > 0.5f) {
        Finding f { Finding::Clips, 0, QStringLiteral("The song clips"), QStringLiteral("It goes %1 over the top. The file may crackle on its loudest moments.").arg(db(peak)), {}, peak + 1 };
        f.fix = limited ? QStringLiteral("Lower the master by %1").arg(db(f.amount)) : QStringLiteral("Add a limiter");
        out.push_back(f);
    }
    if (loud > -8) out.push_back({ Finding::TooLoud, 0, QStringLiteral("The song is pressed very hard"), QStringLiteral("%1 LUFS: streaming services will turn it down to about -14, and what is left is a song without relief. Fine for a club, a pity elsewhere.").arg(double(loud), 0, 'f', 1), QStringLiteral("Lower the master by 3 dB"), 3 });

    float music = 0;            // all that plays with the voice
    for (size_t i = 1; i < tracks.size(); ++i) {
        const Heard& t = tracks[i];
        if (const float l = t.sound.loudness.integrated(); !t.bus && t.role != Role::Voice && l > -65) music += power(l);
    }
    for (size_t i = 1; i < tracks.size(); ++i) {
        const Heard& t = tracks[i];
        if (t.bus) continue;
        const float l = t.sound.loudness.integrated();
        if (l < -65) {
            if (t.plays && t.sound.loudness.truePeak() < -60) out.push_back({ Finding::Unheard, t.id, QStringLiteral("“%1” plays, but nobody hears it").arg(t.name), QStringLiteral("There are notes or sounds on it. Look at its fader, its effects, or a volume that is automated to nothing."), {}, 0 });
            continue;
        }
        const double low = t.sound.lowMiddle + t.sound.lowSides, all = low + t.sound.high;
        if ((t.role == Role::Bass || t.role == Role::Kick) && t.sound.lowSides > low * 0.12)
            out.push_back({ Finding::WideLow, t.id, QStringLiteral("The low notes of “%1” are not in the middle").arg(t.name), QStringLiteral("The two sides do not play the same thing down there. On one speaker, a phone or in a club, a part of the bass disappears."), QStringLiteral("Put it in the middle"), 0 });
        if (t.role == Role::Bass || t.role == Role::Kick || t.role == Role::Voice || t.role == Role::Kit) {
            const float lean = float(10 * std::log10((t.sound.left + 1e-12) / (t.sound.right + 1e-12)));
            if (std::abs(lean) > 3 && std::abs(t.pan) > 0.05f)
                out.push_back({ Finding::Leans, t.id, QStringLiteral("“%1” leans to the %2").arg(t.name, lean > 0 ? QStringLiteral("left") : QStringLiteral("right")), QStringLiteral("What carries a song is usually in the middle, as strong on both sides."), QStringLiteral("Centre it"), 0 });
        }
        if (t.role == Role::Voice) {
            if (music > 0) if (const float gap = 10 * std::log10(music) - l; gap > 7) {
                const float up = std::min(6.f, gap - 4);
                out.push_back({ Finding::Buried, t.id, QStringLiteral("“%1” is under the music").arg(t.name), QStringLiteral("Everything else together is %1 louder. The words will be hard to follow.").arg(db(gap)), QStringLiteral("Raise it by %1").arg(db(up)), up });
            }
            if (low > all * 0.2) out.push_back({ Finding::Rumble, t.id, QStringLiteral("There is a rumble under “%1”").arg(t.name), QStringLiteral("Steps, the wind or a truck: nothing a voice needs, and it takes the room of the bass."), QStringLiteral("Cut the rumble"), 0 });
        }
    }
    return out;
}

bool run(const std::function<bool(double)>& progress, std::vector<Finding>& out, QString* error) {
    auto& a = App::get();
    std::vector<TrackMeasure> measures;
    AudioEngine::ExportOptions o;
    o.tailSeconds = 0;
    o.measures = &measures;
    if (!a.engine().exportSong(o, progress, error)) return false;
    auto g = a.project().lock();
    const Project& p = a.project();
    std::vector<Heard> tracks;
    const auto add = [&](const Track& t, size_t slot) {
        if (slot >= measures.size()) return;
        const bool solo = std::any_of(p.tracks.begin(), p.tracks.end(), [](const Track& o) { return o.solo; });
        const bool clips = std::any_of(p.clips.begin(), p.clips.end(), [&](const Clip& c) {
            if (c.track != t.id || c.muted) return false;
            const Pattern* n = c.type == ClipType::Notes ? p.pattern(c.patternId) : nullptr;
            return c.type == ClipType::Audio || (n && !n->notes.empty());
        });
        tracks.push_back({ t.id, t.name, roughmix::roleOf(t), t.pan, clips && !t.muted && !solo && t.output != NO_OUTPUT, t.kind == TrackKind::Bus, measures[slot] });
    };
    add(p.master, 0);
    for (size_t i = 0; i < p.tracks.size(); ++i) add(p.tracks[i], i + 1);
    const EffectType limiter = effectForFeature(QStringLiteral("effect:Limiter"));
    out = look(tracks, std::any_of(p.master.effects.begin(), p.master.effects.end(), [&](const EffectSlot& e) { return e.type == limiter && !e.bypass; }));
    return true;
}

static void set(EffectSlot& e, const char* name, float v) {
    const auto& infos = effectParams(e.type);
    for (size_t i = 0; i < infos.size() && i < e.params.size(); ++i) if (infos[i].name == QLatin1String(name)) e.params[i] = v;
}

// The one that is there already, or a new one at this end of the chain
static EffectSlot* effectOn(Project& p, Track& t, const char* feature, bool first) {
    const EffectType type = effectForFeature(QLatin1String(feature));
    for (EffectSlot& e : t.effects) if (e.type == type) { e.bypass = false; return &e; }
    if (nativeProvides(type) != QLatin1String(feature) || !PluginManager::instance().hasFeature(QLatin1String(feature)) || t.effects.size() >= MAX_EFFECTS_PER_TRACK) return nullptr;
    EffectSlot e;
    e.uid = p.newId();
    e.type = type;
    e.params = defaultValues(effectParams(type));
    ++p.structureVersion;
    return &*t.effects.insert(first ? t.effects.begin() : t.effects.end(), e);
}

bool repair(const Finding& f) {
    auto& p = App::get().project();
    auto g = p.lock();
    Track* t = f.track ? p.track(f.track) : &p.master;
    if (!t || f.fix.isEmpty()) return false;
    const auto move = [&](float by) { t->volume = roughmix::volumeOf(roughmix::faderDb(t->volume) + by); return true; };
    switch (f.kind) {
    case Finding::Clips: {
        const EffectType limiter = effectForFeature(QStringLiteral("effect:Limiter"));
        const bool limited = std::any_of(t->effects.begin(), t->effects.end(), [&](const EffectSlot& e) { return e.type == limiter && !e.bypass; });
        return limited ? move(-f.amount) : effectOn(p, *t, "effect:Limiter", false) || move(-f.amount);
    }
    case Finding::TooLoud: return move(-f.amount);
    case Finding::Buried: return move(f.amount);
    case Finding::Leans: t->pan = 0; return true;
    case Finding::WideLow: {
        EffectSlot* e = effectOn(p, *t, "effect:Utility", false);
        if (e) set(*e, "Channels", 1);
        return e;
    }
    case Finding::Rumble: {
        EffectSlot* e = effectOn(p, *t, "effect:Utility", true);
        if (e) set(*e, "Rumble filter", 1);
        return e;
    }
    case Finding::Unheard: break;
    }
    return false;
}

} // namespace halfstar::mixcheck
