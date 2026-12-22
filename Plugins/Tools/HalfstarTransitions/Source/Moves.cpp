#include "Moves.h"
#include "core/Automation.h"

#include <algorithm>
#include <cmath>

namespace halfstar::moves {

static const QString ECHO = QStringLiteral("Echo throws"), REVERB = QStringLiteral("Reverb washes");

bool isOurs(const Track& t) { return t.kind == TrackKind::Bus && (t.name == ECHO || t.name == REVERB); }

namespace {

int indexOf(EffectType type, const char* name) {
    const auto& infos = effectParams(type);
    for (size_t i = 0; i < infos.size(); ++i) if (infos[i].name == QLatin1String(name)) return int(i);
    return -1;
}

float value(const EffectSlot& e, const char* name) {
    const int i = indexOf(e.type, name);
    return i >= 0 && i < int(e.params.size()) ? e.params[size_t(i)] : 0.f;
}

using Settings = std::vector<std::pair<const char*, float>>;
EffectSlot effect(Project& p, EffectType type, const Settings& settings) {
    EffectSlot e;
    e.uid = p.newId();
    e.type = type;
    e.params = defaultValues(effectParams(type));
    for (const auto& [name, v] : settings) if (const int i = indexOf(type, name); i >= 0) e.params[size_t(i)] = v;
    return e;
}

QString idOf(int track, const EffectSlot& e, const char* name) { return QStringLiteral("fx/%1/%2/%3").arg(track).arg(e.uid).arg(indexOf(e.type, name)); }

// Where a setting is just before a tick: at the end of what moves it before, or where it was put
float before(Project& p, const QString& param, int tick) {
    const Clip* last = nullptr;
    for (const Clip& c : p.clips)
        if (c.type == ClipType::Automation && c.paramId == param && !c.muted && !c.points.empty() && c.start + c.length <= tick && (!last || c.start + c.length > last->start + last->length)) last = &c;
    if (last) return automation::valueAt(last->points, last->offset + last->length);
    const ParamRef ref = resolveParam(p, param);
    // While the song plays, the setting may be moving
    for (const auto& a : p.automated) if (a.param == param) return ref.info.toNorm(a.resting);
    return ref.norm();
}

} // namespace

int write(Project& p, Move move, int track, const std::vector<int>& places, int length, bool ends, QString* problem) {
    const auto fail = [&](const QString& why) { if (problem) *problem = why; return 0; };
    Track* t = p.track(track);
    if (!t) return fail(QStringLiteral("This track is not there any more."));

    // Which settings move. Between two of them, the effect lets everything through
    const bool send = move == Move::Throw || move == Move::Wash, fade = move == Move::FadeIn || move == Move::FadeOut;
    const EffectType type = move == Move::Throw ? EffectType::Delay : move == Move::Wash ? EffectType::Reverb : move == Move::Stop ? effectForFeature(QStringLiteral("effect:Vinyl")) : EffectType::Filter;
    if (!fade && effectParams(type).empty()) return fail(QStringLiteral("The effect that does this is turned off: see Settings › Plugins."));
    if (send && track == MASTER_ID) return fail(QStringLiteral("Choose one track: a voice, a snare, a melody. Everything at once would be a mess."));
    if (!fade && !send && !t->frozen.isEmpty()) return fail(QStringLiteral("“%1” is frozen: unfreeze it first.").arg(t->name));

    std::vector<int> room;      // where there is some, before each place
    for (const int at : places) if (std::min(at, length) >= TICKS_PER_STEP) room.push_back(at);
    if (room.empty()) return fail(QStringLiteral("There is no room before the first bar of the song."));
    const auto start = [&](int at) { return std::max(0, at - length); };
    const auto taken = [&](const QString& param, int at) {
        return std::any_of(p.clips.begin(), p.clips.end(), [&](const Clip& c) { return c.type == ClipType::Automation && c.paramId == param && c.start < at && c.start + c.length > start(at); });
    };

    std::vector<QString> params;
    bool fresh = false;         // the effect, or the send, is not there yet
    if (fade) params = { QStringLiteral("tr/%1/vol").arg(track) };
    else if (send) {
        const QString& name = move == Move::Throw ? ECHO : REVERB;
        const auto bus = std::find_if(p.tracks.begin(), p.tracks.end(), [&](const Track& b) { return b.kind == TrackKind::Bus && b.name == name; });
        if (bus != p.tracks.end() && bus->id == track) return fail(QStringLiteral("Choose the track that is sent there, not the echo itself."));
        if (bus != p.tracks.end() && std::any_of(t->sends.begin(), t->sends.end(), [&](const Send& s) { return s.target == bus->id; })) params = { QStringLiteral("tr/%1/send/%2").arg(track).arg(bus->id) };
        else if (bus != p.tracks.end() && p.leadsTo(bus->id, track)) return fail(QStringLiteral("“%1” goes through this track: it cannot be sent back to it.").arg(name));
    } else {
        for (const EffectSlot& e : t->effects) {
            if (e.type != type || e.bypass) continue;
            if (move == Move::Open && value(e, "Type") == 0 && value(e, "Frequency") > 19000) params = { idOf(track, e, "Frequency") };
            if (move == Move::Thin && value(e, "Type") == 1 && value(e, "Frequency") < 21) params = { idOf(track, e, "Frequency") };
            if (move == Move::Stop && value(e, "Mix") == 0) params = { idOf(track, e, "Mix"), idOf(track, e, "Motor") };
            if (!params.empty()) break;
        }
        if (params.empty() && t->effects.size() >= 32) return fail(QStringLiteral("“%1” has no room for another effect.").arg(t->name));
    }
    fresh = params.empty();
    std::erase_if(room, [&](int at) { return std::any_of(params.begin(), params.end(), [&](const QString& id) { return taken(id, at); }); });
    if (room.empty()) return fail(QStringLiteral("Something already moves this there. Remove its automation clip first."));

    if (fresh && send) {
        const QString& name = move == Move::Throw ? ECHO : REVERB;
        int bus = 0;
        for (const Track& b : p.tracks) if (b.kind == TrackKind::Bus && b.name == name) bus = b.id;
        if (!bus) {
            Track& b = p.addTrack(TrackKind::Bus, InstrumentType::Sampler, name);
            bus = b.id;
            b.effects.push_back(move == Move::Throw ? effect(p, type, { { "Feedback", 0.5f }, { "Tone", 4000.f }, { "Mix", 1.f } }) : effect(p, type, { { "Size", 0.85f }, { "Low cut", 300.f }, { "Mix", 1.f } }));
        }
        t = p.track(track);     // the list of tracks may have moved
        t->sends.push_back({ bus, 0.f, false });
        params = { QStringLiteral("tr/%1/send/%2").arg(track).arg(bus) };
    } else if (fresh) {
        const EffectSlot e = effect(p, type, move == Move::Open ? Settings { { "Type", 0.f }, { "Frequency", 20000.f } } : move == Move::Thin ? Settings { { "Type", 1.f }, { "Frequency", 20.f } }
                                                 : Settings { { "Dust", 0.f }, { "Surface", 0.f }, { "Wear", 0.f }, { "Width", 1.f }, { "Warp", 0.f }, { "Unsteady", 0.f }, { "Mix", 0.f } });
        // On everything, before what keeps the song under its loudest level
        t->effects.insert(track == MASTER_ID ? t->effects.begin() : t->effects.end(), e);
        if (move == Move::Stop) params = { idOf(track, e, "Mix"), idOf(track, e, "Motor") };
        else params = { idOf(track, e, "Frequency") };
    }
    if (move == Move::Stop) {       // still when the part begins
        const double seconds = p.tempoMap().secondsBetween(start(room.front()), room.front());
        for (EffectSlot& e : t->effects) if (params.front() == idOf(track, e, "Mix")) if (const int i = indexOf(type, "Stop time"); i >= 0) e.params[size_t(i)] = float(std::clamp(seconds * 0.85, 0.1, 4.0));
    }

    for (const int at : room) {
        const int from = start(at), long_ = at - from;
        const bool stays = ends && at == places.back();
        for (size_t i = 0; i < params.size(); ++i) {
            const ParamRef ref = resolveParam(p, params[i]);
            if (!ref.valid()) continue;
            const float rest = before(p, params[i], from);
            Clip c;
            c.id = p.newId();
            c.type = ClipType::Automation;
            c.track = track;
            c.start = from;
            c.length = long_;
            c.paramId = params[i];
            // Up to the last moment, then back at once: the part begins as if nothing had happened
            const auto climb = [&](float a, float b, float curve) { c.points = { { 0, a, curve, false }, { long_ - 1, b, 0, true } }; if (!stays) c.points.push_back({ long_, rest, 0, false }); };
            const auto hold = [&](float v) { c.points = { { 0, v, 0, true }, { long_, rest, 0, false } }; };
            switch (move) {
            case Move::Open: c.points = { { 0, ref.info.toNorm(220), 0.1f, false }, { long_, rest, 0, false } }; break;
            case Move::Thin: climb(rest, ref.info.toNorm(700), 0); break;
            case Move::FadeIn: c.points = { { 0, 0, -0.15f, false }, { long_, rest, 0, false } }; break;
            case Move::FadeOut: climb(rest, 0, 0.1f); break;
            case Move::Throw: hold(ref.info.toNorm(0.8f)); break;
            case Move::Wash: climb(rest, ref.info.toNorm(0.9f), 0.2f); break;
            default: hold(i ? 0.f : 1.f); break;        // heard, and its motor off
            }
            p.clips.push_back(std::move(c));
        }
    }
    // Seen under the track, to be changed by hand
    for (const QString& id : params) if (!t->automation.contains(id)) t->automation << id;
    ++p.structureVersion;
    return int(room.size());
}

} // namespace halfstar::moves
