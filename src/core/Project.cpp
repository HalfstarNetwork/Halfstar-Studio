#include "Project.h"
#include "core/SaveFile.h"
#include "Layers.h"
#include "PluginOutputs.h"
#include "NoteEffects.h"
#include "Pads.h"
#include "Modulation.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <thread>
#include <unordered_set>
#include <algorithm>
#include <QRegularExpression>
#include <map>

namespace halfstar {

static const char* kNoteNames[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

QString noteName(int key) {
    // "C5 = middle C" (MIDI 60), the convention most producers know
    return QString("%1%2").arg(kNoteNames[((key % 12) + 12) % 12]).arg(key / 12);
}

QString scaleName(ScaleType s) {
    switch (s) {
    case ScaleType::None: return QStringLiteral("None");
    case ScaleType::Minor: return QStringLiteral("Minor");
    case ScaleType::Major: return QStringLiteral("Major");
    case ScaleType::HarmonicMinor: return QStringLiteral("Harmonic minor");
    case ScaleType::Phrygian: return QStringLiteral("Phrygian");
    case ScaleType::Dorian: return QStringLiteral("Dorian");
    case ScaleType::MinorPentatonic: return QStringLiteral("Minor pentatonic");
    default: return {};
    }
}

bool noteInScale(int key, int root, ScaleType s) {
    static const std::vector<int> steps[] = {
        { 0,1,2,3,4,5,6,7,8,9,10,11 },
        { 0,2,3,5,7,8,10 },
        { 0,2,4,5,7,9,11 },
        { 0,2,3,5,7,8,11 },
        { 0,1,3,5,7,8,10 },
        { 0,2,3,5,7,9,10 },
        { 0,3,5,7,10 },
    };
    int idx = std::clamp(int(s), 0, int(ScaleType::Count) - 1);
    int rel = ((key - root) % 12 + 12) % 12;
    const auto& v = steps[idx];
    return std::find(v.begin(), v.end(), rel) != v.end();
}

QColor Project::paletteColor(int i) {
    // Hues at an even distance and of similar weight, told apart at a glance on dark and light
    static const QColor c[] = {
        QColor("#d9534f"), QColor("#e2873a"), QColor("#d9b13b"), QColor("#7fb04a"),
        QColor("#3fa67a"), QColor("#35a3ad"), QColor("#4a90d0"), QColor("#6776d6"),
        QColor("#8f66cc"), QColor("#bb5fb8"), QColor("#d65c8b"), QColor("#8d96a5"),
    };
    return c[((i % 12) + 12) % 12];
}

// Projects made with the first palette (greyish) get the colours that replaced it
static QColor modernColor(const QColor& c) {
    static const QColor old[] = {
        QColor("#d0697a"), QColor("#cf8a5c"), QColor("#c9b25e"), QColor("#73b07f"),
        QColor("#5aa8a0"), QColor("#5f93c9"), QColor("#7f86cf"), QColor("#a07fc9"),
        QColor("#c77fa8"), QColor("#93ad62"), QColor("#5aa3b8"), QColor("#b88a7a"),
    };
    static const int now[] = { 0, 1, 2, 4, 5, 6, 7, 8, 9, 3, 5, 11 };
    for (int i = 0; i < 12; ++i) if (c == old[i]) return Project::paletteColor(now[i]);
    return c;
}

Project::Project() { clear(); }

void Project::clear() {
    automated.clear();
    heldParams.clear();
    macros = {};
    lfos.clear();
    midiLinks.clear();
    markers.clear();
    lyrics.clear();
    mixes.clear();
    mix = 0;
    reference.clear();
    title = QStringLiteral("Untitled");
    bpm = 120.0;
    tempos.clear();
    meter = {};
    scaleRoot = 0;
    tuning = {};
    scale = ScaleType::None;
    loopStart = 0;
    loopEnd = TICKS_PER_BAR;
    looping = true;
    tracks.clear();
    patterns.clear();
    clips.clear();
    nextId = 1;
    master = Track();
    master.output = -1;
    master.id = MASTER_ID;
    master.name = QStringLiteral("Master");
    master.kind = TrackKind::Bus;
    master.color = QColor("#9aa0aa");
    EffectSlot lim;
    lim.uid = newId();
    lim.type = EffectType::Limiter;
    lim.params = defaultValues(effectParams(EffectType::Limiter));
    master.effects.push_back(lim);
    ++structureVersion;
}

Track* Project::track(int id) {
    if (id == MASTER_ID) return &master;
    for (auto& t : tracks) if (t.id == id) return &t;
    return nullptr;
}
const Track* Project::track(int id) const {
    if (id == MASTER_ID) return &master;
    for (auto& t : tracks) if (t.id == id) return &t;
    return nullptr;
}
void Project::cutCircles() {
    std::map<int, std::pair<int, std::vector<Send>>> ways;
    for (Track& t : tracks) {
        ways[t.id] = { t.output, std::move(t.sends) };
        t.output = MASTER_ID;
        t.sends.clear();
    }
    // Put back one by one
    for (auto& [id, way] : ways) {
        Track* t = track(id);
        // Only a bus takes other tracks, and not the ones that a plugin fills: they are heard on the master
        const Track* to = track(way.first);
        if (way.first <= 0 || (to && to->kind == TrackKind::Bus && !to->outputOf && !leadsTo(way.first, id))) t->output = way.first;
        for (const Send& s : way.second) if (!leadsTo(s.target, id)) t->sends.push_back(s);
    }
}
bool Project::leadsTo(int from, int to) const {
    std::vector<int> ahead { from };
    for (size_t i = 0; i < ahead.size(); ++i) {
        if (ahead[i] == to) return true;
        const Track* t = ahead[i] > 0 ? track(ahead[i]) : nullptr;
        if (!t) continue;
        const auto add = [&](int id) { if (std::find(ahead.begin(), ahead.end(), id) == ahead.end()) ahead.push_back(id); };
        add(t->output);
        for (const Send& s : t->sends) add(s.target);
    }
    return false;
}

int Project::trackIndex(int id) const {
    for (size_t i = 0; i < tracks.size(); ++i) if (tracks[i].id == id) return int(i);
    return -1;
}
Pattern* Project::pattern(int id) {
    for (auto& p : patterns) if (p.id == id) return &p;
    return nullptr;
}
const Pattern* Project::pattern(int id) const {
    for (auto& p : patterns) if (p.id == id) return &p;
    return nullptr;
}
Clip* Project::clip(int id) {
    for (auto& c : clips) if (c.id == id) return &c;
    return nullptr;
}
EffectSlot* Project::effect(int trackId, int uid) {
    Track* t = track(trackId);
    if (!t) return nullptr;
    for (auto& e : t->effects) if (e.uid == uid) return &e;
    return nullptr;
}
NoteSlot* Project::noteEffect(int trackId, int uid) {
    Track* t = track(trackId);
    if (!t) return nullptr;
    for (auto& s : t->noteEffects) if (s.uid == uid) return &s;
    return nullptr;
}
int Project::linkedCount(int patternId) const {
    int n = 0;
    for (auto& c : clips) n += c.type == ClipType::Notes && c.patternId == patternId;
    return n;
}

Track& Project::addTrack(TrackKind kind, InstrumentType type, const QString& name) {
    Track t;
    t.id = newId();
    t.kind = kind;
    t.type = type;
    t.name = uniqueTrackName(name);
    t.color = paletteColor(int(tracks.size()));
    if (kind == TrackKind::Instrument) t.params = defaultValues(instrumentParams(type));
    tracks.push_back(t);
    ++structureVersion;
    return tracks.back();
}

QString Project::uniqueTrackName(const QString& wanted, int exceptId) const {
    const QString name = wanted.trimmed().isEmpty() ? QStringLiteral("Track") : wanted.trimmed();
    auto taken = [&](const QString& n) {
        return n.compare(QStringLiteral("Master"), Qt::CaseInsensitive) == 0 ||
               std::any_of(tracks.begin(), tracks.end(), [&](const Track& t) { return t.id != exceptId && t.name.compare(n, Qt::CaseInsensitive) == 0; });
    };
    if (!taken(name)) return name;
    // "Kick 2" already there gives "Kick 3", not "Kick 2 2"
    static const QRegularExpression number(QStringLiteral("^(.*\\S)\\s+(\\d{1,3})$"));
    const auto m = number.match(name);
    const QString base = m.hasMatch() ? m.captured(1) : name;
    for (int n = m.hasMatch() ? m.captured(2).toInt() + 1 : 2;; ++n) {
        const QString candidate = QStringLiteral("%1 %2").arg(base).arg(n);
        if (!taken(candidate)) return candidate;
    }
}

// The sidechain source of an effect, as a number of track; nullptr when it has none
static float* sidechainOf(EffectSlot& e) {
    const int i = sidechainParam(e.type);
    return i >= 0 && size_t(i) < e.params.size() ? &e.params[size_t(i)] : nullptr;
}

template <class F> void Project::editTrackList(F edit) {
    auto sidechains = [this](auto fn) {
        auto visit = [&](Track& t) {
            for (auto& e : t.effects) if (float* source = sidechainOf(e)) fn(e, *source);
        };
        for (auto& t : tracks) visit(t);
        visit(master);
    };
    std::map<int, int> source; // effect uid -> track id
    sidechains([&](EffectSlot& e, float& number) {
        const int n = int(number);
        if (n > 0 && n <= int(tracks.size())) source[e.uid] = tracks[size_t(n - 1)].id;
    });
    // The mixes that are kept have the same effects, with other settings
    std::vector<std::pair<float*, int>> kept;
    for (Mix& m : mixes) for (MixStrip& s : m.strips) for (auto& e : s.effects)
        if (float* number = sidechainOf(e); number && *number > 0 && int(*number) <= int(tracks.size())) kept.push_back({ number, tracks[size_t(*number) - 1].id });
    edit();
    for (const auto& [number, track] : kept) *number = float(trackNumber(track));
    sidechains([&](EffectSlot& e, float& number) {
        if (const auto it = source.find(e.uid); it != source.end()) number = float(trackNumber(it->second));
    });
    ++structureVersion;
}

int Project::insertTrack(int index, const Track& t) {
    index = std::clamp(index, 0, int(tracks.size()));
    Track added = t;
    // Its own effects still hold the numbers from before the insertion
    std::vector<std::pair<size_t, int>> sources;
    for (size_t i = 0; i < added.effects.size(); ++i)
        if (const float* number = sidechainOf(added.effects[i]); number && int(*number) > index) sources.push_back({ i, int(*number) + 1 });
    editTrackList([&] { tracks.insert(tracks.begin() + index, added); });
    for (const auto& [i, n] : sources) *sidechainOf(tracks[size_t(index)].effects[i]) = float(n);
    return added.id;
}

void Project::moveTrack(int id, int beforeId) {
    const int from = trackIndex(id);
    if (from < 0 || id == beforeId) return;
    editTrackList([&] {
        const Track t = tracks[size_t(from)];
        tracks.erase(tracks.begin() + from);
        const int to = beforeId ? trackIndex(beforeId) : -1;
        tracks.insert(to < 0 ? tracks.end() : tracks.begin() + to, t);
    });
}

void Project::removeTrack(int id) {
    for (const int bus : outputs::of(*this, id)) removeTrack(bus);      // nothing would fill them
    // What went through a bus goes where the bus went: the group around it, or the master
    const Track* gone = track(id);
    const Track* next = gone && gone->output > 0 ? track(gone->output) : nullptr;
    const int out = next && next->kind == TrackKind::Bus ? next->id : MASTER_ID;
    editTrackList([&] {
        tracks.erase(std::remove_if(tracks.begin(), tracks.end(), [id](const Track& t) { return t.id == id; }), tracks.end());
    });
    clips.erase(std::remove_if(clips.begin(), clips.end(), [id](const Clip& c) { return c.track == id; }), clips.end());
    for (auto& t : tracks) {
        if (t.output == id) t.output = out;
        if (t.notesFrom == id) t.notesFrom = 0;
        if (t.source == id) t.source = 0;
        t.sends.erase(std::remove_if(t.sends.begin(), t.sends.end(), [id](const Send& s) { return s.target == id; }), t.sends.end());
    }
    for (Mix& m : mixes) {
        std::erase_if(m.strips, [id](const MixStrip& s) { return s.track == id; });
        for (MixStrip& s : m.strips) std::erase_if(s.sends, [id](const Send& to) { return to.target == id; });
    }
    // The automation of what was sent to it
    const QString sent = QStringLiteral("/send/%1").arg(id);
    std::erase_if(clips, [&](const Clip& c) { return c.type == ClipType::Automation && c.paramId.endsWith(sent); });
    for (auto& t : tracks) t.automation.removeIf([&](const QString& param) { return param.endsWith(sent); });
    removeUnusedPatterns();
    pruneLinks();
    ++structureVersion;
}

template <class F> static void eraseLinks(Project& p, F gone) {
    std::erase_if(p.lfos, [&](const Lfo& l) { return gone(l.param); });
    for (Macro& m : p.macros) std::erase_if(m.targets, [&](const MacroTarget& t) { return gone(t.param); });
    std::erase_if(p.midiLinks, [&](const MidiLink& l) { return gone(l.param); });
}

void Project::removeSend(int trackId, int bus) {
    Track* t = track(trackId);
    if (!t) return;
    std::erase_if(t->sends, [bus](const Send& s) { return s.target == bus; });
    // Another mix of the song may still have it, with what moves it
    for (const Mix& m : mixes)
        for (const MixStrip& s : m.strips)
            if (m.id != mix && s.track == trackId && std::any_of(s.sends.begin(), s.sends.end(), [bus](const Send& x) { return x.target == bus; })) return;
    const QString param = QStringLiteral("tr/%1/send/%2").arg(trackId).arg(bus);
    std::erase_if(clips, [&](const Clip& c) { return c.type == ClipType::Automation && c.paramId == param; });
    t->automation.removeAll(param);
    eraseLinks(*this, [&](const QString& p) { return p == param; });
    pruneLinks();
}

void Project::pruneLinks() {
    // A plugin that is missing keeps its links: only the place counts, not what is in it
    const auto gone = [this](const QString& param) {
        const QStringList at = param.split(QLatin1Char('/'));
        if (at.size() < 3) return true;
        if (at[0] == QLatin1String("live")) return at[1] == QLatin1String("clip") && !clip(at[2].toInt());
        if (at[0] == QLatin1String("tr")) return !track(at[1].toInt()) || (at[2] == QLatin1String("send") && !track(at.value(3).toInt()));
        if (at[0] == QLatin1String("fx")) return !effect(at[1].toInt(), at[2].toInt());
        if (at[0] == QLatin1String("nf")) return !noteEffect(at[1].toInt(), at[2].toInt());
        if (at[0] == QLatin1String("lfo")) return std::none_of(lfos.begin(), lfos.end(), [&](const Lfo& l) { return l.id == at[2].toInt(); });
        return modulation::macroOf(param) < 0;
    };
    eraseLinks(*this, gone);
}

void Project::dropLinks(const QString& prefix) {
    eraseLinks(*this, [&](const QString& param) { return param.startsWith(prefix); });
    pruneLinks();       // what moved the LFOs that are gone
}

std::vector<PluginParam>* Project::pluginParams(const QString& prefix) {
    const QStringList at = prefix.split(QLatin1Char('/'));
    if (at.size() >= 3 && at[0] == QLatin1String("tr") && at[2] == QLatin1String("v")) {
        Track* t = track(at[1].toInt());
        return t && t->isInstrument() ? &t->exposed : nullptr;
    }
    if (at.size() >= 4 && at[0] == QLatin1String("fx") && at[3] == QLatin1String("v")) {
        EffectSlot* e = effect(at[1].toInt(), at[2].toInt());
        return e ? &e->exposed : nullptr;
    }
    return nullptr;
}

void Project::removePluginParam(const QString& param) {
    auto* list = pluginParams(param);
    if (!list) return;
    const unsigned id = param.section(QLatin1Char('/'), -1).toUInt();
    std::erase_if(*list, [id](const PluginParam& p) { return p.id == id; });
    std::erase_if(clips, [&](const Clip& c) { return c.type == ClipType::Automation && c.paramId == param; });
    for (auto& t : tracks) t.automation.removeAll(param);
    master.automation.removeAll(param);
    eraseLinks(*this, [&](const QString& p) { return p == param; });
    pruneLinks();
}

QString Project::macroName(int n) const {
    const QString& name = macros[size_t(std::clamp(n, 0, MACRO_COUNT - 1))].name;
    return name.isEmpty() ? QStringLiteral("Macro %1").arg(n + 1) : name;
}

Clip& Project::addNoteClip(int trackId, int start, int length, int patternLength) {
    Pattern p;
    p.id = newId();
    p.length = std::max(TICKS_PER_STEP, patternLength > 0 ? patternLength : length);   // a pattern is a step at least
    patterns.push_back(p);
    Clip c;
    c.id = newId();
    c.type = ClipType::Notes;
    c.track = trackId;
    c.start = start;
    c.length = length;
    c.patternId = p.id;
    clips.push_back(c);
    return clips.back();
}

Clip& Project::duplicateClip(int clipId, int start, bool linked) {
    Clip copy = *clip(clipId);
    copy.id = newId();
    copy.start = start;
    clips.push_back(copy);
    if (!linked) makeUnique(copy.id);
    return *clip(copy.id);
}

void Project::makeUnique(int clipId) {
    Clip* c = clip(clipId);
    if (!c || c->type != ClipType::Notes) return;
    const Pattern* src = pattern(c->patternId);
    if (!src || linkedCount(c->patternId) <= 1) return;
    Pattern copy = *src;
    copy.id = newId();
    patterns.push_back(copy);
    clip(clipId)->patternId = copy.id;
}

Clip* Project::noteClipAt(int trackId, int tick) {
    Clip* best = nullptr;
    for (auto& c : clips)
        if (c.type == ClipType::Notes && c.track == trackId && tick >= c.start && tick < c.start + c.length)
            if (!best || c.start > best->start) best = &c; // the last one started wins
    return best;
}

void Project::removeClip(int id) {
    clips.erase(std::remove_if(clips.begin(), clips.end(), [id](const Clip& c) { return c.id == id; }), clips.end());
    removeUnusedPatterns();
}

void Project::removeUnusedPatterns() {
    std::unordered_set<int> used;
    for (const auto& c : clips) if (c.type == ClipType::Notes) used.insert(c.patternId);
    std::erase_if(patterns, [&](const Pattern& p) { return !used.count(p.id); });
}

int Project::songLengthTicks() const {
    int end = 0;
    for (auto& c : clips) end = std::max(end, c.start + c.length);
    return meter.roundUp(end);
}

// ---------------------------------------------------------------------------
// Files
// ---------------------------------------------------------------------------
static QString relPath(const QString& path, const QString& base) {
    if (base.isEmpty() || path.isEmpty()) return path;
    const QString b = QDir::cleanPath(base) + QLatin1Char('/');
    const QString p = QDir::cleanPath(path);
    return p.startsWith(b, Qt::CaseInsensitive) ? QStringLiteral("./") + p.mid(b.size()) : path;
}

static QString absPath(const QString& path, const QString& base) {
    if (base.isEmpty() || !path.startsWith(QStringLiteral("./"))) return path;
    return QDir::cleanPath(base + QLatin1Char('/') + path.mid(2));
}

QStringList Project::referencedFiles() const {
    QStringList l;
    for (auto& t : tracks) {
        if (!t.samplePath.isEmpty()) l << t.samplePath;
        for (auto& f : t.padSamples) if (!f.isEmpty()) l << f;
        for (auto& more : t.padMore) l << more.sounds;
        if (!t.frozen.isEmpty()) l << t.frozen;
    }
    const auto given = [&](const auto& strip) { for (const auto& e : strip.effects) if (!e.file.isEmpty()) l << e.file; };
    for (auto& t : tracks) given(t);
    given(master);
    for (auto& m : mixes) for (auto& s : m.strips) given(s);
    for (auto& c : clips) if (c.type == ClipType::Audio) {
        if (!c.audioPath.isEmpty()) l << c.audioPath;
        for (auto& t : c.sung) l << t.path;
    }
    l.removeDuplicates();
    return l;
}

void Project::replaceFile(const QString& from, const QString& to) {
    const auto g = lock();
    for (auto& t : tracks) {
        if (t.samplePath == from) t.samplePath = to;
        for (auto& f : t.padSamples) if (f == from) f = to;
        for (auto& more : t.padMore) for (auto& f : more.sounds) if (f == from) f = to;
        if (t.frozen == from) t.frozen = to;
        for (auto& e : t.effects) if (e.file == from) e.file = to;
    }
    for (auto& e : master.effects) if (e.file == from) e.file = to;
    for (auto& m : mixes) for (auto& s : m.strips) for (auto& e : s.effects) if (e.file == from) e.file = to;
    for (auto& c : clips) {
        if (c.audioPath == from) c.audioPath = to;
        for (auto& t : c.sung) if (t.path == from) t.path = to;
    }
    ++structureVersion;
}

// What was changed in a recording: the notes of the voice, and the timing
static void correctionsToJson(QJsonObject& j, const std::vector<VoiceNote>& voice, const std::vector<WarpPoint>& warp) {
    if (std::any_of(voice.begin(), voice.end(), [](const VoiceNote& n) { return n.moved(); })) {
        QJsonArray list;
        const auto fine = [](double v) { return std::round(v * 1000) / 1000; };
        for (const VoiceNote& n : voice) list.append(QJsonArray { fine(n.from), fine(n.to), fine(n.pitch), fine(n.target), fine(n.steady) });
        j["voice"] = list;
    }
    if (!warp.empty()) {
        QJsonArray list;
        for (const WarpPoint& p : warp) list.append(QJsonArray { p.in, p.tick });
        j["warp"] = list;
    }
}
static void correctionsFromJson(const QJsonObject& j, std::vector<VoiceNote>& voice, std::vector<WarpPoint>& warp) {
    for (const auto& v : j["voice"].toArray()) {
        const QJsonArray n = v.toArray();
        const VoiceNote note { n.at(0).toDouble(), n.at(1).toDouble(), float(n.at(2).toDouble()), float(n.at(3).toDouble()), std::clamp(float(n.at(4).toDouble()), 0.f, 1.f) };
        if (note.to > note.from && (voice.empty() || note.from >= voice.back().from)) voice.push_back(note);
    }
    for (const auto& v : j["warp"].toArray()) {
        const WarpPoint p { v.toArray().at(0).toDouble(), v.toArray().at(1).toInt() };
        if (p.tick > (warp.empty() ? 0 : warp.back().tick) && p.in > (warp.empty() ? 0 : warp.back().in)) warp.push_back(p);
    }
}

static QJsonArray floatsToJson(const std::vector<float>& v) {
    QJsonArray a;
    for (float f : v) a.append(double(f));
    return a;
}
static std::vector<float> floatsFromJson(const QJsonValue& val, const std::vector<ParamInfo>& infos) {
    std::vector<float> v = defaultValues(infos);
    const QJsonArray a = val.toArray();
    if (infos.empty()) { for (auto x : a) v.push_back(float(x.toDouble())); return v; }
    for (int i = 0; i < a.size() && i < int(v.size()); ++i) v[size_t(i)] = float(a[i].toDouble());
    return v;
}

static void exposedToJson(QJsonObject& o, const std::vector<PluginParam>& params) {
    if (params.empty()) return;
    QJsonArray a;
    for (const auto& p : params) a.append(QJsonArray { double(p.id), p.name, p.unit, p.steps, double(p.value), double(p.def) });
    o["exposed"] = a;
}
static std::vector<PluginParam> exposedFromJson(const QJsonObject& o) {
    std::vector<PluginParam> out;
    for (const auto v : o["exposed"].toArray()) {
        const QJsonArray a = v.toArray();
        PluginParam p { unsigned(a[0].toDouble()), a[1].toString(), a[2].toString(), std::max(0, a[3].toInt()), 0.f, 0.f };
        p.value = std::clamp(float(a[4].toDouble()), 0.f, p.info().max);
        p.def = std::clamp(float(a[5].toDouble()), 0.f, p.info().max);
        out.push_back(p);
    }
    return out;
}

static QJsonArray effectsToJson(const std::vector<EffectSlot>& effects, const QString& baseDir) {
    QJsonArray fx;
    for (auto& e : effects) {
        QJsonObject f;
        f["uid"] = e.uid; f["type"] = int(e.type);
        if (isDynamic(e.type)) f["native"] = nativeProvides(e.type); // run-time type: stored by feature
        f["bypass"] = e.bypass; f["params"] = floatsToJson(e.params);
        if (e.trim != 0.f) f["trim"] = double(e.trim);
        if (e.amount != 1.f) f["amount"] = double(e.amount);
        if (e.part != EffectPart::All) f["part"] = int(e.part);
        if (e.split != splitInfo().def) f["split"] = double(e.split);
        if (!e.other.empty()) { f["other"] = floatsToJson(e.other); f["onB"] = e.onB; }
        if (e.finish) f["finish"] = true;
        if (!e.file.isEmpty()) f["file"] = relPath(e.file, baseDir);
        if (!e.pluginPath.isEmpty()) {
            f["plugin"] = e.pluginPath; f["pluginName"] = e.pluginName;
            f["pluginState"] = QString::fromLatin1(e.pluginState.toBase64());
            exposedToJson(f, e.exposed);
        }
        fx.append(f);
    }
    return fx;
}

static std::vector<EffectSlot> effectsFromJson(const QJsonArray& a, const QString& baseDir) {
    std::vector<EffectSlot> out;
    for (auto fv : a) {
        QJsonObject f = fv.toObject();
        EffectSlot e;
        e.uid = f["uid"].toInt();
        e.type = f.contains("native") ? effectForFeature(f["native"].toString())
                                      : EffectType(std::clamp(f["type"].toInt(), 0, int(EffectType::Count) - 1));
        e.bypass = f["bypass"].toBool();
        e.trim = std::clamp(float(f["trim"].toDouble()), -36.f, 36.f);
        e.amount = std::clamp(float(f["amount"].toDouble(1)), 0.f, 1.f);
        e.part = EffectPart(std::clamp(f["part"].toInt(), 0, int(EffectPart::High)));
        e.split = std::clamp(float(f["split"].toDouble(double(splitInfo().def))), splitInfo().min, splitInfo().max);
        e.finish = f["finish"].toBool();
        e.file = absPath(f["file"].toString(), baseDir);
        e.params = floatsFromJson(f["params"], effectParams(e.type));
        if (f.contains("other")) { e.other = floatsFromJson(f["other"], effectParams(e.type)); e.onB = f["onB"].toBool(); }
        e.pluginPath = f["plugin"].toString(); e.pluginName = f["pluginName"].toString();
        e.pluginState = QByteArray::fromBase64(f["pluginState"].toString().toLatin1());
        e.exposed = exposedFromJson(f);
        out.push_back(e);
    }
    return out;
}

static QJsonArray noteEffectsToJson(const std::vector<NoteSlot>& effects) {
    QJsonArray a;
    for (const NoteSlot& s : effects) a.append(QJsonObject { { "uid", s.uid }, { "type", s.type }, { "bypass", s.bypass }, { "params", floatsToJson(s.params) } });
    return a;
}
static std::vector<NoteSlot> noteEffectsFromJson(const QJsonArray& a) {
    std::vector<NoteSlot> out;
    for (const auto v : a) {
        const QJsonObject o = v.toObject();
        if (o["type"].toString().isEmpty() || out.size() >= size_t(MAX_NOTE_EFFECTS)) continue;
        NoteSlot s { o["uid"].toInt(), o["type"].toString(), o["bypass"].toBool(), {} };
        const auto& infos = notefx::paramsOf(s.type);
        s.params = floatsFromJson(o["params"], infos);
        for (size_t i = 0; i < infos.size(); ++i) s.params[i] = std::clamp(s.params[i], infos[i].min, infos[i].max);
        out.push_back(std::move(s));
    }
    return out;
}

static QJsonArray sendsToJson(const std::vector<Send>& sends) {
    QJsonArray a;
    for (auto& s : sends) {
        QJsonObject o { { "target", s.target }, { "level", s.level } };
        if (s.pre) o["pre"] = true;
        a.append(o);
    }
    return a;
}

static std::vector<Send> sendsFromJson(const QJsonArray& a) {
    std::vector<Send> out;
    for (auto v : a) {
        const QJsonObject o = v.toObject();
        out.push_back({ o["target"].toInt(), std::clamp(float(o["level"].toDouble(0.5)), 0.f, 1.f), o["pre"].toBool() });
    }
    return out;
}

static QJsonObject mixerToJson(const Track& t, const QString& baseDir) {
    QJsonObject j;
    if (t.written) j["written"] = t.written;
    j["volume"] = t.volume; j["pan"] = t.pan; j["muted"] = t.muted; j["solo"] = t.solo; j["output"] = t.output;
    if (t.bend != 0.f) j["bend"] = t.bend;
    if (t.delay != 0.f) j["delay"] = t.delay;
    if (!t.machine.isEmpty()) { j["machine"] = t.machine; j["machineChannel"] = t.machineChannel; }
    if (t.group) j["group"] = true;
    if (t.outputOf) { j["outputOf"] = t.outputOf; j["outputPair"] = t.outputPair; }
    if (t.folded) j["folded"] = true;
    if (!t.sends.empty()) j["sends"] = sendsToJson(t.sends);
    j["effects"] = effectsToJson(t.effects, baseDir);
    return j;
}

static void mixerFromJson(Track& t, const QJsonObject& j, const QString& baseDir) {
    t.volume = std::clamp(float(j["volume"].toDouble(0.8)), 0.f, 1.f); t.pan = std::clamp(float(j["pan"].toDouble()), -1.f, 1.f);
    t.bend = std::clamp(float(j["bend"].toDouble()), -12.f, 12.f);
    t.delay = std::clamp(float(j["delay"].toDouble()), -Track::MAX_DELAY, Track::MAX_DELAY);
    t.machine = j["machine"].toString();
    t.machineChannel = std::clamp(j["machineChannel"].toInt(1), 1, 16);
    t.group = j["group"].toBool();
    t.outputOf = std::max(0, j["outputOf"].toInt());
    t.outputPair = std::max(0, j["outputPair"].toInt());
    t.folded = t.group && j["folded"].toBool();
    t.written = std::clamp(j["written"].toInt(), -36, 36);
    t.muted = j["muted"].toBool(); t.solo = j["solo"].toBool(); t.output = j["output"].toInt(MASTER_ID);
    t.sends = sendsFromJson(j["sends"].toArray());
    t.effects = effectsFromJson(j["effects"].toArray(), baseDir);
}

static QJsonArray mixesToJson(const std::vector<Mix>& mixes, const QString& baseDir) {
    QJsonArray out;
    for (const Mix& m : mixes) {
        QJsonArray strips;
        for (const MixStrip& s : m.strips) {
            QJsonObject j { { "track", s.track }, { "volume", s.volume }, { "pan", s.pan } };
            if (s.muted) j["muted"] = true;
            if (!s.sends.empty()) j["sends"] = sendsToJson(s.sends);
            if (!s.effects.empty()) j["effects"] = effectsToJson(s.effects, baseDir);
            strips.append(j);
        }
        out.append(QJsonObject { { "id", m.id }, { "name", m.name }, { "strips", strips } });
    }
    return out;
}

static std::vector<Mix> mixesFromJson(const QJsonArray& a, const QString& baseDir) {
    std::vector<Mix> out;
    for (const auto v : a) {
        Mix m { v.toObject()["id"].toInt(), v.toObject()["name"].toString(), {} };
        for (const auto w : v.toObject()["strips"].toArray()) {
            const QJsonObject j = w.toObject();
            m.strips.push_back({ j["track"].toInt(), std::clamp(float(j["volume"].toDouble(0.8)), 0.f, 1.f), std::clamp(float(j["pan"].toDouble()), -1.f, 1.f),
                                 j["muted"].toBool(), sendsFromJson(j["sends"].toArray()), effectsFromJson(j["effects"].toArray(), baseDir) });
        }
        out.push_back(std::move(m));
    }
    return out;
}

static QJsonArray notesToJson(const std::vector<Note>& notes) {
    QJsonArray a;
    for (auto& n : notes) {
        QJsonArray x { n.start, n.length, n.key, double(n.velocity), n.roll, n.slide ? 1 : 0 };
        const bool own = n.pan != 0.f || n.fine != 0.f, waits = n.every != 1 || own;
        if (n.chance < 1.f || n.mute || n.marks || waits) x.append(double(n.chance));
        if (n.mute || n.marks || waits) x.append(n.mute ? 1 : 0);
        if (n.marks || waits) x.append(n.marks);
        if (waits) { x.append(n.every); x.append(n.turn); }
        if (own) { x.append(double(n.pan)); x.append(double(n.fine)); }
        a.append(x);
    }
    return a;
}

static std::vector<Note> notesFromJson(const QJsonArray& a) {
    std::vector<Note> out;
    for (auto nv : a) {
        const QJsonArray x = nv.toArray();
        Note n;
        // Within reason: a damaged file must not keep the audio thread busy for ever
        n.start = std::clamp(x[0].toInt(), 0, MAX_TICKS); n.length = std::clamp(x[1].toInt(), 1, MAX_TICKS); n.key = std::clamp(x[2].toInt(), 0, 127);
        n.velocity = std::clamp(float(x[3].toDouble(0.8)), 0.f, 1.f); n.roll = std::clamp(x[4].toInt(1), 1, 32); n.slide = x[5].toInt() != 0;
        n.chance = std::clamp(float(x.at(6).toDouble(1.0)), 0.f, 1.f);
        n.mute = x.at(7).toInt() != 0;
        n.marks = x.at(8).toInt() & Note::AllMarks;
        n.every = std::clamp(x.at(9).toInt(1), 0, Note::MAX_EVERY);
        n.turn = std::clamp(x.at(10).toInt(1), 1, n.every ? n.every : 2);
        n.pan = std::clamp(float(x.at(11).toDouble()), -1.f, 1.f);
        n.fine = std::clamp(float(x.at(12).toDouble()), -Note::MAX_FINE, Note::MAX_FINE);
        out.push_back(n);
    }
    return out;
}

// While the song plays, automation moves the parameters: what is saved are their resting values
class RestingValues {
public:
    explicit RestingValues(const Project& p) : m_p(const_cast<Project&>(p)) { swap(&Project::Automated::last, &Project::Automated::resting); }
    ~RestingValues() { swap(&Project::Automated::resting, &Project::Automated::last); }
private:
    void swap(float Project::Automated::*from, float Project::Automated::*to) {
        for (const auto& a : m_p.automated)
            if (const ParamRef r = resolveParam(m_p, a.param); r.valid() && *r.value == a.*from) *r.value = a.*to;
    }
    Project& m_p;   // put back as it was: nobody else sees it, the project is locked
};

static QJsonArray pointsToJson(const std::vector<AutoPoint>& points) {
    QJsonArray pts;
    for (auto& p : points) {
        QJsonArray a { p.tick, double(p.value) };
        if (p.curve != 0.f || p.hold) a.append(double(p.curve));
        if (p.hold) a.append(1);
        pts.append(a);
    }
    return pts;
}
static std::vector<AutoPoint> pointsFromJson(const QJsonValue& v) {
    std::vector<AutoPoint> points;
    for (auto pv : v.toArray()) {
        const QJsonArray a = pv.toArray();
        points.push_back({ std::clamp(a.at(0).toInt(), -MAX_TICKS, MAX_TICKS), float(a.at(1).toDouble()), std::clamp(float(a.at(2).toDouble(0)), -1.f, 1.f), a.at(3).toInt(0) != 0 });
    }
    return points;
}

// Macros, LFOs and MIDI controllers. Left out when there are none
static void linksToJson(const Project& p, QJsonObject& o) {
    QJsonArray macros, lfos, midi;
    bool used = false;
    for (const Macro& m : p.macros) {
        QJsonArray targets;
        for (const auto& t : m.targets) targets.append(QJsonArray { t.param, double(t.from), double(t.to) });
        macros.append(QJsonObject { { "name", m.name }, { "value", double(m.value) }, { "targets", targets } });
        used |= !m.name.isEmpty() || m.value != 0.f || !m.targets.empty();
    }
    for (const Lfo& l : p.lfos) {
        QJsonObject j { { "id", l.id }, { "param", l.param }, { "on", l.on }, { "values", floatsToJson(l.values) } };
        if (!l.points.empty()) j["points"] = pointsToJson(l.points);
        lfos.append(j);
    }
    for (const MidiLink& l : p.midiLinks) midi.append(QJsonArray { l.channel, l.control, l.param });
    if (used) o["macros"] = macros;
    if (!lfos.isEmpty()) o["lfos"] = lfos;
    if (!midi.isEmpty()) o["midi"] = midi;
}

static void linksFromJson(Project& p, const QJsonObject& o) {
    const QJsonArray macros = o["macros"].toArray();
    for (int i = 0; i < MACRO_COUNT && i < macros.size(); ++i) {
        const QJsonObject j = macros[i].toObject();
        Macro& m = p.macros[size_t(i)];
        m.name = j["name"].toString();
        m.value = std::clamp(float(j["value"].toDouble()), 0.f, 1.f);
        for (const auto v : j["targets"].toArray()) {
            const QJsonArray t = v.toArray();
            m.targets.push_back({ t[0].toString(), std::clamp(float(t[1].toDouble(0)), 0.f, 1.f), std::clamp(float(t[2].toDouble(1)), 0.f, 1.f) });
        }
    }
    for (const auto v : o["lfos"].toArray()) {
        const QJsonObject j = v.toObject();
        Lfo l;
        l.id = j["id"].toInt();
        l.param = j["param"].toString();
        l.on = j["on"].toBool(true);
        l.values = floatsFromJson(j["values"], modulation::lfoParams());
        for (size_t i = 0; i < l.values.size(); ++i) l.values[i] = std::clamp(l.values[i], modulation::lfoParams()[i].min, modulation::lfoParams()[i].max);
        l.points = pointsFromJson(j["points"]);
        modulation::tidyPoints(l.points);
        p.lfos.push_back(l);
    }
    for (const auto v : o["midi"].toArray()) {
        const QJsonArray l = v.toArray();
        p.midiLinks.push_back({ std::clamp(l[0].toInt(), 0, 15), std::clamp(l[1].toInt(), 0, 255), l[2].toString() });
    }
    p.pruneLinks();
}

void ProjectMutex::letSoundPass() {
    if (!m_wanted || m_depth != 1) return;
    m_depth = 0;
    m_mutex.unlock();
    while (m_wanted) std::this_thread::yield();     // it is waking up: taking the lock again now would pass before it
    m_mutex.lock();
    m_depth = 1;
}

void Project::copyTo(Project& to, bool withPatterns) const {
    const auto g = lock();
    const RestingValues resting(*this);
    static_cast<ProjectData&>(to) = *this;
    if (withPatterns) to.patterns = patterns; else to.patterns.clear();
    to.automated.clear();
    to.heldParams.clear();
}

void Project::adopt(Project& other) {
    const auto g = lock();
    std::swap(static_cast<ProjectData&>(*this), static_cast<ProjectData&>(other));
    patterns.swap(other.patterns);
    automated.clear();
    heldParams.clear();
    fixNextId();
    ++structureVersion;
}

QJsonObject Project::toJson(const QString& baseDir) const {
    Project copy;
    copyTo(copy);
    return copy.write(baseDir);
}

QJsonObject patternToJson(const Pattern& p) {
    QJsonObject j;
    j["id"] = p.id; j["length"] = p.length; j["swing"] = p.swing;
    j["notes"] = notesToJson(p.notes);
    return j;
}

Pattern patternFromJson(const QJsonObject& j) {
    Pattern p;
    p.id = j["id"].toInt(); p.length = std::clamp(j["length"].toInt(TICKS_PER_BAR), TICKS_PER_STEP, MAX_TICKS);
    p.swing = std::clamp(float(j["swing"].toDouble()), 0.f, 1.f);
    p.notes = notesFromJson(j["notes"].toArray());
    return p;
}

QJsonObject Project::write(const QString& baseDir) const {
    QJsonObject o;
    o["format"] = "halfstar-studio";
    o["version"] = 2;
    o["title"] = title;
    o["tags"] = QJsonArray::fromStringList(tags);
    o["notes"] = notes;
    o["createdAt"] = createdAt.toString(Qt::ISODate);
    o["bpm"] = bpm;
    if (!tempos.empty()) {
        QJsonArray list;
        for (const auto& t : tempos) list.append(QJsonArray { t.tick, t.bpm, t.glide ? 1 : 0 });
        o["tempos"] = list;
    }
    if (meter != TimeSignature {}) o["meter"] = meter.name();
    o["scaleRoot"] = scaleRoot;
    if (!tuning.usual()) o["tuning"] = tuningToJson(tuning);
    o["scale"] = int(scale);
    o["loopStart"] = loopStart;
    o["loopEnd"] = loopEnd;
    o["looping"] = looping;
    o["nextId"] = nextId;

    QJsonArray trs;
    for (auto& t : tracks) {
        QJsonObject j = mixerToJson(t, baseDir);
        j["id"] = t.id; j["name"] = t.name; j["color"] = t.color.name(); j["kind"] = int(t.kind);
        if (t.kind == TrackKind::Instrument) {
            j["instrument"] = int(t.type);
            if (isDynamic(t.type)) j["native"] = nativeProvides(t.type);
            j["params"] = floatsToJson(t.params);
            if (!t.samplePath.isEmpty()) j["sample"] = relPath(t.samplePath, baseDir);
            if (t.bankPreset) j["bankPreset"] = t.bankPreset;
            // One field per pad, so that two people can change two pads in a session
            for (size_t i = 0; i < t.padSamples.size(); ++i)
                if (!t.padSamples[i].isEmpty()) j[QStringLiteral("pad%1").arg(i + 1)] = relPath(t.padSamples[i], baseDir);
            for (size_t i = 0; i < t.padMore.size(); ++i) {
                if (t.padMore[i].muted) j[QStringLiteral("pad%1muted").arg(i + 1)] = true;
                if (t.padMore[i].solo) j[QStringLiteral("pad%1solo").arg(i + 1)] = true;
                if (t.padMore[i].sounds.isEmpty()) continue;
                QJsonArray sounds;
                for (const QString& f : t.padMore[i].sounds) sounds.append(relPath(f, baseDir));
                j[QStringLiteral("pad%1more").arg(i + 1)] = sounds;
                if (t.padMore[i].pick) j[QStringLiteral("pad%1pick").arg(i + 1)] = t.padMore[i].pick;
            }
            if (!t.slicePoints.empty()) j["slices"] = floatsToJson(t.slicePoints);
            if (!t.noteEffects.empty()) j["noteEffects"] = noteEffectsToJson(t.noteEffects);
            if (t.notesFrom) j["notesFrom"] = t.notesFrom;
            if (!t.pluginPath.isEmpty()) {
                j["plugin"] = t.pluginPath; j["pluginName"] = t.pluginName;
                j["pluginState"] = QString::fromLatin1(t.pluginState.toBase64());
                exposedToJson(j, t.exposed);
            }
        }
        if (t.input) j["input"] = t.input;
        if (t.source) j["source"] = t.source;
        if (!t.frozen.isEmpty()) { j["frozen"] = relPath(t.frozen, baseDir); j["frozenKey"] = t.frozenKey; }
        if (!t.automation.isEmpty()) j["automation"] = QJsonArray::fromStringList(t.automation);
        trs.append(j);
    }
    o["tracks"] = trs;
    o["master"] = mixerToJson(master, baseDir);
    if (!mixes.empty()) { o["mixes"] = mixesToJson(mixes, baseDir); o["mix"] = mix; }

    QJsonArray pats;
    for (auto& p : patterns) pats.append(patternToJson(p));
    o["patterns"] = pats;

    QJsonArray cls;
    for (auto& c : clips) {
        QJsonObject j;
        j["id"] = c.id; j["type"] = int(c.type); j["track"] = c.track; j["start"] = c.start;
        j["length"] = c.length; j["offset"] = c.offset;
        if (!c.name.isEmpty()) j["name"] = c.name;
        if (c.color.isValid()) j["color"] = c.color.name();
        if (c.muted) j["muted"] = true;
        if (c.transpose) j["transpose"] = c.transpose;
        if (c.fadeIn) j["fadeIn"] = c.fadeIn;
        if (c.fadeOut) j["fadeOut"] = c.fadeOut;
        switch (c.type) {
        case ClipType::Notes: j["pattern"] = c.patternId; break;
        case ClipType::Audio:
            j["audio"] = relPath(c.audioPath, baseDir); j["tempoSync"] = c.tempoSync; j["sourceBpm"] = c.sourceBpm;
            j["gain"] = c.gain; j["pitch"] = c.pitch;
            correctionsToJson(j, c.voice, c.warp);
            if (!c.points.empty()) j["points"] = pointsToJson(c.points);
            if (c.takes > 1) { j["takes"] = c.takes; j["take"] = c.take; j["takeLength"] = c.takeLength; }
            if (c.takes > 1 && !c.sung.empty()) {
                QJsonArray list;
                for (const SungTake& t : c.sung) {
                    QJsonObject o { { "audio", relPath(t.path, baseDir) }, { "shift", t.shift }, { "tempoSync", t.tempoSync }, { "sourceBpm", t.sourceBpm } };
                    correctionsToJson(o, t.voice, t.warp);
                    list.append(o);
                }
                j["sung"] = list;
            }
            break;
        case ClipType::Automation: {
            j["param"] = c.paramId;
            j["points"] = pointsToJson(c.points);
            break;
        }
        }
        cls.append(j);
    }
    o["clips"] = cls;
    if (!reference.isEmpty()) o["reference"] = relPath(reference, baseDir);
    if (!markers.empty()) {
        QJsonArray ms;
        for (auto& m : markers) ms.append(QJsonArray { m.tick, m.name });
        o["markers"] = ms;
    }
    if (!lyrics.empty()) {
        QJsonArray lines;
        for (const auto& l : lyrics) lines.append(QJsonArray { l.id, l.tick, l.text });
        o["lyrics"] = lines;
    }
    linksToJson(*this, o);
    return o;
}

void Project::addTempo(TempoPoint t) {
    t.bpm = std::clamp(t.bpm, MIN_BPM, MAX_BPM);
    std::erase_if(tempos, [&](const TempoPoint& o) { return o.tick == t.tick; });
    tempos.insert(std::upper_bound(tempos.begin(), tempos.end(), t, [](const TempoPoint& a, const TempoPoint& b) { return a.tick < b.tick; }), t);
}

void Project::setTempo(int tick, double value) {
    value = std::clamp(value, MIN_BPM, MAX_BPM);
    TempoPoint* here = nullptr;
    for (TempoPoint& t : tempos) if (t.tick <= tick) here = &t;
    (here ? here->bpm : bpm) = value;
}

void Project::sortMarkers() {
    std::stable_sort(markers.begin(), markers.end(), [](const Marker& a, const Marker& b) { return a.tick < b.tick; });
    markers.erase(std::unique(markers.begin(), markers.end(), [](const Marker& a, const Marker& b) { return a.tick == b.tick; }), markers.end());
}

static void readCommon(Project& p, const QJsonObject& o) {
    p.title = o["title"].toString(QStringLiteral("Untitled"));
    p.tags.clear();
    for (auto t : o["tags"].toArray()) p.tags << t.toString();
    p.notes = o["notes"].toString();
    p.createdAt = QDateTime::fromString(o["createdAt"].toString(), Qt::ISODate);
    if (!p.createdAt.isValid()) p.createdAt = QDateTime::currentDateTime();
    p.bpm = std::clamp(o["bpm"].toDouble(120), MIN_BPM, MAX_BPM);
    p.tempos.clear();
    for (const auto& v : o["tempos"].toArray()) {
        const QJsonArray t = v.toArray();
        p.addTempo({ std::max(0, t.at(0).toInt()), t.at(1).toDouble(120), t.at(2).toInt() != 0 });
    }
    const QStringList meter = o["meter"].toString().split(QLatin1Char('/'));
    p.meter = meter.size() == 2 ? TimeSignature { meter[0].toInt(), meter[1].toInt() } : TimeSignature {};
    if (!p.meter.valid()) p.meter = {};
    p.scaleRoot = o["scaleRoot"].toInt(0);
    p.tuning = tuningFromJson(o["tuning"].toObject());
    p.scale = ScaleType(std::clamp(o["scale"].toInt(0), 0, int(ScaleType::Count) - 1));
    p.nextId = o["nextId"].toInt(1);
}

static void readInstrument(Track& t, const QJsonObject& j, const QString& baseDir, const char* typeKey) {
    t.type = j.contains("native") ? instrumentForFeature(j["native"].toString()) : InstrumentType(std::clamp(j[typeKey].toInt(), 0, int(InstrumentType::SoundFont)));
    t.params = floatsFromJson(j["params"], instrumentParams(t.type));
    t.samplePath = absPath(j["sample"].toString(), baseDir);
    t.bankPreset = std::max(0, j["bankPreset"].toInt());
    if (t.type == InstrumentType::DrumPads)
        for (int i = 1; i <= 16; ++i) {
            t.padSamples.push_back(absPath(j[QStringLiteral("pad%1").arg(i)].toString(), baseDir));
            PadMore& more = t.padMore.emplace_back();
            for (const auto& f : j[QStringLiteral("pad%1more").arg(i)].toArray())
                if (const QString path = absPath(f.toString(), baseDir); !path.isEmpty() && more.sounds.size() < pads::MOST - 1) more.sounds << path;
            more.pick = std::clamp(j[QStringLiteral("pad%1pick").arg(i)].toInt(), 0, int(PadMore::PickCount) - 1);
            more.muted = j[QStringLiteral("pad%1muted").arg(i)].toBool();
            more.solo = j[QStringLiteral("pad%1solo").arg(i)].toBool();
        }
    for (auto s : j["slices"].toArray()) t.slicePoints.push_back(float(s.toDouble()));
    t.noteEffects = noteEffectsFromJson(j["noteEffects"].toArray());
    t.notesFrom = std::max(0, j["notesFrom"].toInt());
    t.pluginPath = j["plugin"].toString(); t.pluginName = j["pluginName"].toString();
    t.pluginState = QByteArray::fromBase64(j["pluginState"].toString().toLatin1());
    t.exposed = exposedFromJson(j);
}

static void readClipCommon(Clip& c, const QJsonObject& j, const QString& baseDir) {
    c.id = j["id"].toInt();
    c.start = std::clamp(j["start"].toInt(), 0, MAX_TICKS); c.length = std::clamp(j["length"].toInt(), 1, MAX_TICKS);
    c.offset = std::clamp(j["offset"].toInt(), -MAX_TICKS, MAX_TICKS);
    c.name = j["name"].toString();
    if (j.contains("color")) c.color = QColor(j["color"].toString());
    c.muted = j["muted"].toBool();
    c.transpose = std::clamp(j["transpose"].toInt(), -48, 48);
    c.fadeIn = std::max(0, j["fadeIn"].toInt());
    c.fadeOut = std::max(0, j["fadeOut"].toInt());
    c.audioPath = absPath(j["audio"].toString(), baseDir); c.tempoSync = j["tempoSync"].toBool(true);
    c.sourceBpm = std::clamp(j["sourceBpm"].toDouble(), 0.0, 1000.0); c.gain = std::clamp(float(j["gain"].toDouble(1)), 0.f, 4.f);
    c.pitch = std::clamp(float(j["pitch"].toDouble()), -48.f, 48.f);
    correctionsFromJson(j, c.voice, c.warp);
    c.takes = std::clamp(j["takes"].toInt(1), 1, 10000);
    c.take = std::clamp(j["take"].toInt(0), 0, c.takes - 1);
    c.takeLength = std::max(0, j["takeLength"].toInt(0));
    for (const auto& v : j["sung"].toArray()) {
        const QJsonObject o = v.toObject();
        SungTake t;
        t.path = absPath(o["audio"].toString(), baseDir);
        t.shift = std::clamp(o["shift"].toInt(), -MAX_TICKS, MAX_TICKS);
        t.tempoSync = o["tempoSync"].toBool(true);
        t.sourceBpm = std::clamp(o["sourceBpm"].toDouble(), 0.0, 1000.0);
        correctionsFromJson(o, t.voice, t.warp);
        c.sung.push_back(std::move(t));
    }
    if (!c.sung.empty() && int(c.sung.size()) != c.takes) { c.sung.clear(); c.takes = 1; c.take = c.takeLength = 0; }    // a damaged file: what was heard stays
    c.paramId = j["param"].toString();
    c.points = pointsFromJson(j["points"]);
}

// Ids stay unique: the next one follows the largest of our range
void Project::fixNextId() {
    const bool all = m_lastId <= 0;
    int maxId = all ? 0 : m_firstId - 1;
    const auto seen = [&](int id) { if (all || (id >= m_firstId && id <= m_lastId)) maxId = std::max(maxId, id); };
    for (auto& t : tracks) { seen(t.id); for (auto& e : t.effects) seen(e.uid); for (auto& e : t.noteEffects) seen(e.uid); }
    for (auto& e : master.effects) seen(e.uid);
    for (auto& m : mixes) { seen(m.id); for (auto& s : m.strips) for (auto& e : s.effects) seen(e.uid); }
    for (auto& p : patterns) seen(p.id);
    for (auto& c : clips) seen(c.id);
    for (auto& l : lfos) seen(l.id);
    for (auto& l : lyrics) seen(l.id);
    const bool kept = all || (nextId >= m_firstId && nextId <= m_lastId);
    // A damaged file can say any number: there must be some left for what comes next
    maxId = std::min(maxId, INT_MAX - (1 << 24));
    nextId = kept ? std::max(std::min(nextId, INT_MAX - (1 << 24)), maxId + 1) : maxId + 1;
}

void Project::setIdRange(int first, int last) {
    m_firstId = first;
    m_lastId = last;
    fixNextId();
}

bool Project::fromJson(const QJsonObject& o, const QString& baseDir) {
    if (o["format"].toString() != "halfstar-studio") return false;
    clear();
    tracks.clear();
    master.effects.clear();
    if (o["version"].toInt(1) < 2) {
        if (!fromJsonV1(o, baseDir)) return false;
    } else {
        readCommon(*this, o);
        loopStart = std::clamp(o["loopStart"].toInt(0), 0, MAX_TICKS);
        loopEnd = std::min(o["loopEnd"].toInt(meter.barTicks()), MAX_TICKS);
        looping = o["looping"].toBool(true);
        for (auto v : o["markers"].toArray()) markers.push_back({ std::max(0, v.toArray().at(0).toInt()), v.toArray().at(1).toString() });
        sortMarkers();
        for (const auto& v : o["lyrics"].toArray()) {
            const QJsonArray l = v.toArray();
            lyrics.push_back({ l.at(0).toInt(), std::max(-1, l.at(1).toInt(-1)), l.at(2).toString() });
        }
        reference = o["reference"].toString().isEmpty() ? QString() : absPath(o["reference"].toString(), baseDir);
        for (auto v : o["tracks"].toArray()) {
            QJsonObject j = v.toObject();
            Track t;
            t.id = j["id"].toInt(); t.name = j["name"].toString(); t.color = modernColor(QColor(j["color"].toString()));
            t.kind = TrackKind(std::clamp(j["kind"].toInt(), 0, 2));
            if (t.kind == TrackKind::Instrument) readInstrument(t, j, baseDir, "instrument");
            mixerFromJson(t, j, baseDir);
            t.frozen = absPath(j["frozen"].toString(), baseDir);
            t.frozenKey = j["frozenKey"].toString();
            t.input = std::clamp(j["input"].toInt(), -63, 64);
            t.source = std::max(j["source"].toInt(), Track::THE_MASTER);
            for (auto a : j["automation"].toArray()) t.automation << a.toString();
            tracks.push_back(t);
        }
        mixerFromJson(master, o["master"].toObject(), baseDir);
        mixes = mixesFromJson(o["mixes"].toArray(), baseDir);
        mix = mixes.empty() ? 0 : o["mix"].toInt();
        for (auto v : o["patterns"].toArray()) patterns.push_back(patternFromJson(v.toObject()));
        for (auto v : o["clips"].toArray()) {
            QJsonObject j = v.toObject();
            Clip c;
            readClipCommon(c, j, baseDir);
            c.type = ClipType(std::clamp(j["type"].toInt(), 0, 2));
            c.track = j["track"].toInt();
            c.patternId = j["pattern"].toInt(-1);
            if (!track(c.track)) continue;
            clips.push_back(c);
        }
    }
    layers::repair(*this);
    outputs::repair(*this);
    cutCircles();
    master.id = MASTER_ID;
    master.kind = TrackKind::Bus;
    master.name = QStringLiteral("Master");
    master.output = -1;
    linksFromJson(*this, o);
    // Every automated parameter has its lane (the ones of the master were not shown before)
    for (const auto& c : clips)
        if (Track* t = c.type == ClipType::Automation ? track(c.track) : nullptr; t && !t->automation.contains(c.paramId)) t->automation << c.paramId;
    // Projects made before names had to be unique
    for (size_t i = 0; i < tracks.size(); ++i) {
        const auto same = [&](const Track& t) { return t.name.compare(tracks[i].name, Qt::CaseInsensitive) == 0; };
        if (std::any_of(tracks.begin(), tracks.begin() + i, same)) tracks[i].name = uniqueTrackName(tracks[i].name, tracks[i].id);
    }
    if (loopEnd <= loopStart) loopEnd = loopStart + meter.barTicks();
    fixNextId();
    ++structureVersion;
    return true;
}

// Version 1 (channels + shared patterns + free lanes + numbered mixer inserts):
// each channel becomes a track; a pattern clip becomes one note clip per
// channel playing in it; audio and automation lanes become audio tracks.
bool Project::fromJsonV1(const QJsonObject& o, const QString& baseDir) {
    readCommon(*this, o);
    const QJsonArray mx = o["mixer"].toArray();
    auto mixerAt = [&mx](int i) { return i >= 0 && i < mx.size() ? mx[i].toObject() : QJsonObject(); };
    nextId = std::max(nextId, 100000); // fresh ids for what we create below
    std::map<int, int> insertToTrack;  // old mixer insert -> track id

    for (auto v : o["channels"].toArray()) {
        QJsonObject j = v.toObject();
        Track t;
        t.id = j["id"].toInt(); t.name = j["name"].toString(); t.color = QColor(j["color"].toString());
        t.kind = TrackKind::Instrument;
        readInstrument(t, j, baseDir, "type");
        const int insert = j["mixer"].toInt(1);
        QJsonObject m = mixerAt(insert);
        if (!insertToTrack.count(insert)) {
            t.effects = effectsFromJson(m["effects"].toArray(), baseDir);
            insertToTrack[insert] = t.id;
        }
        t.volume = float(j["volume"].toDouble(0.8)) * float(m["volume"].toDouble(0.8)) / 0.8f;
        t.pan = float(j["pan"].toDouble());
        t.muted = j["muted"].toBool();
        tracks.push_back(t);
    }
    mixerFromJson(master, mixerAt(0), baseDir);
    master.sends.clear();

    // Patterns: notes per channel
    struct OldPattern { int length; float swing; std::map<int, std::vector<Note>> notes; };
    std::map<int, OldPattern> old;
    for (auto v : o["patterns"].toArray()) {
        QJsonObject j = v.toObject();
        OldPattern p;
        p.length = std::max(1, j["steps"].toInt(16)) * TICKS_PER_STEP;
        p.swing = float(j["swing"].toDouble());
        QJsonObject n = j["notes"].toObject();
        for (auto it = n.begin(); it != n.end(); ++it) p.notes[it.key().toInt()] = notesFromJson(it.value().toArray());
        old[j["id"].toInt()] = p;
    }
    // One new pattern per (old pattern, channel), shared by all its clips
    std::map<std::pair<int, int>, int> converted;
    auto patternFor = [&](int oldId, int channel) {
        auto key = std::make_pair(oldId, channel);
        auto it = converted.find(key);
        if (it != converted.end()) return it->second;
        Pattern p;
        p.id = newId();
        p.length = old[oldId].length;
        p.swing = old[oldId].swing;
        p.notes = old[oldId].notes[channel];
        patterns.push_back(p);
        converted[key] = p.id;
        return p.id;
    };

    const QJsonArray lanes = o["lanes"].toArray();
    std::map<int, int> laneTrack; // lane -> audio track id
    auto audioTrackFor = [&](int lane) {
        auto it = laneTrack.find(lane);
        if (it != laneTrack.end()) return it->second;
        const QJsonObject l = lane >= 0 && lane < lanes.size() ? lanes[lane].toObject() : QJsonObject();
        Track t;
        t.id = newId();
        t.kind = TrackKind::Audio;
        t.name = l["name"].toString(QStringLiteral("Audio"));
        t.color = QColor(l["color"].toString(QStringLiteral("#5f93c9")));
        t.muted = l["muted"].toBool();
        tracks.push_back(t);
        laneTrack[lane] = t.id;
        return t.id;
    };

    for (auto v : o["clips"].toArray()) {
        QJsonObject j = v.toObject();
        const int type = j["type"].toInt();
        if (type == 0) { // pattern
            const int pid = j["pattern"].toInt(-1);
            if (!old.count(pid)) continue;
            for (auto& [ch, notes] : old[pid].notes) {
                if (notes.empty() || !track(ch)) continue;
                Clip c;
                readClipCommon(c, j, baseDir);
                c.id = newId();
                c.type = ClipType::Notes;
                c.track = ch;
                c.patternId = patternFor(pid, ch);
                clips.push_back(c);
            }
        } else {
            Clip c;
            readClipCommon(c, j, baseDir);
            c.type = ClipType(std::clamp(type, 1, 2));
            if (c.type == ClipType::Automation) {
                // "ch/<id>/..." became "tr/<id>/..."; mixer automation is dropped
                if (c.paramId.startsWith(QStringLiteral("ch/"))) c.paramId = QStringLiteral("tr/") + c.paramId.mid(3);
                const QStringList parts = c.paramId.split(QLatin1Char('/'));
                if (parts.size() < 3 || parts[0] != QStringLiteral("tr") || !track(parts[1].toInt())) continue;
                c.track = parts[1].toInt();
                if (!track(c.track)->automation.contains(c.paramId)) track(c.track)->automation << c.paramId;
            } else {
                c.track = audioTrackFor(j["lane"].toInt());
            }
            clips.push_back(c);
        }
    }
    // Without any song arrangement: put the first pattern on the timeline
    if (clips.empty() && !old.empty()) {
        const int pid = old.begin()->first;
        for (auto& [ch, notes] : old[pid].notes) {
            if (notes.empty() || !track(ch)) continue;
            Clip c;
            c.id = newId();
            c.track = ch;
            c.length = old[pid].length;
            c.patternId = patternFor(pid, ch);
            clips.push_back(c);
        }
    }
    loopStart = 0;
    loopEnd = std::max(TICKS_PER_BAR, std::min(4 * TICKS_PER_BAR, songLengthTicks()));
    looping = true;
    return true;
}

bool Project::save(const QString& path, QString* err) const {
    return saveFile(path, QJsonDocument(toJson(QFileInfo(path).absolutePath())).toJson(QJsonDocument::Indented), err);
}

bool Project::load(const QString& path, QString* err) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (err) *err = f.errorString();
        return false;
    }
    QJsonParseError pe;
    QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &pe);
    if (doc.isNull()) {
        if (err) *err = pe.errorString();
        return false;
    }
    if (!fromJson(doc.object(), QFileInfo(path).absolutePath())) {
        if (err) *err = QStringLiteral("This file is not a Halfstar Studio project.");
        return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
// Generic parameters
// ---------------------------------------------------------------------------
ParamInfo volumeInfo() {
    ParamInfo p; p.name = QStringLiteral("Volume"); p.min = 0; p.max = 1; p.def = 0.8f; p.unit = "%";
    return p;
}
ParamInfo bendInfo() {
    ParamInfo p; p.name = QStringLiteral("Pitch bend"); p.min = -12; p.max = 12; p.def = 0; p.unit = "st";
    return p;
}
ParamInfo sendInfo(const QString& bus) {
    ParamInfo p; p.name = QStringLiteral("Send to %1").arg(bus); p.min = 0; p.max = 1; p.def = 0.4f; p.unit = "%";
    p.help = QStringLiteral("How much of the track also goes to this bus. Automate it to send only one word or one hit to an echo");
    return p;
}

ParamInfo amountInfo() {
    ParamInfo p; p.name = QStringLiteral("Amount"); p.min = 0; p.max = 1; p.def = 1; p.unit = "%";
    p.help = QStringLiteral("How much of the effect is heard. At 0 the sound is as it was before it, at 100% only the effect is heard. Works with every effect, VST included");
    return p;
}
ParamInfo splitInfo() {
    ParamInfo p; p.name = QStringLiteral("Split"); p.min = 40; p.max = 12000; p.def = 200; p.unit = "Hz"; p.kind = ParamKind::Log;
    p.help = QStringLiteral("Where the low notes end and the high ones begin. Only one of the two goes through the effect");
    return p;
}

ParamInfo panInfo() {
    ParamInfo p; p.name = QStringLiteral("Pan"); p.min = -1; p.max = 1; p.def = 0; p.unit = "%";
    return p;
}

ParamRef resolveParam(Project& p, const QString& id) {
    ParamRef r;
    const QStringList parts = id.split('/');
    if (parts.size() < 3) return r;
    if (auto* exposed = p.pluginParams(id)) {
        const unsigned n = parts.back().toUInt();
        for (auto& e : *exposed) {
            if (e.id != n) continue;
            const Track* t = p.track(parts[1].toInt());
            r.value = &e.value;
            r.info = e.info();
            r.label = t->name + " · " + (parts[0] == "fx" ? p.effect(t->id, parts[2].toInt())->pluginName + " · " : QString()) + e.name;
        }
        return r;
    }
    if (parts[0] == "tr") {
        Track* t = p.track(parts[1].toInt());
        if (!t) return r;
        if (parts[2] == "vol") { r.value = &t->volume; r.info = volumeInfo(); }
        else if (parts[2] == "pan") { r.value = &t->pan; r.info = panInfo(); }
        else if (parts[2] == "bend" && t->isInstrument()) { r.value = &t->bend; r.info = bendInfo(); }
        else if (parts[2] == "send" && parts.size() >= 4) {
            const int bus = parts[3].toInt();
            const auto s = std::find_if(t->sends.begin(), t->sends.end(), [bus](const Send& x) { return x.target == bus; });
            const Track* to = p.track(bus);
            if (s == t->sends.end() || !to) return r;
            r.value = &s->level; r.info = sendInfo(to->name);
        }
        else if (parts[2] == "p" && parts.size() >= 4 && t->isInstrument()) {
            int n = parts[3].toInt();
            const auto& infos = instrumentParams(t->type);
            if (n < 0 || n >= int(infos.size()) || n >= int(t->params.size())) return r;
            r.value = &t->params[size_t(n)]; r.info = infos[size_t(n)];
        }
        if (r.value) r.label = t->name + " · " + r.info.name;
    } else if (parts[0] == "fx" && parts.size() >= 4) {
        const int tid = parts[1].toInt();
        EffectSlot* e = p.effect(tid, parts[2].toInt());
        if (!e) return r;
        if (const bool amount = parts[3] == "amount"; amount || parts[3] == "split") {
            r.value = amount ? &e->amount : &e->split;
            r.info = amount ? amountInfo() : splitInfo();
            r.label = p.track(tid)->name + " · " + (e->type == EffectType::Vst3 ? e->pluginName : effectName(e->type)) + " · " + r.info.name;
            return r;
        }
        int n = parts[3].toInt();
        const auto& infos = effectParams(e->type);
        if (n < 0 || n >= int(infos.size()) || n >= int(e->params.size())) return r;
        r.value = &e->params[size_t(n)]; r.info = infos[size_t(n)];
        r.label = p.track(tid)->name + " · " + effectName(e->type) + " · " + r.info.name;
    } else if (parts[0] == "nf" && parts.size() >= 4) {
        const int tid = parts[1].toInt(), n = parts[3].toInt();
        NoteSlot* s = p.noteEffect(tid, parts[2].toInt());
        if (!s) return r;
        const auto& infos = notefx::paramsOf(s->type);
        if (n < 0 || n >= int(infos.size()) || n >= int(s->params.size())) return r;
        r.value = &s->params[size_t(n)]; r.info = infos[size_t(n)];
        r.label = p.track(tid)->name + " · " + notefx::nameOf(*s) + " · " + r.info.name;
    } else if (const int n = modulation::macroOf(id); n >= 0) {
        r.value = &p.macros[size_t(n)].value;
        r.info = modulation::macroParams().front();
        r.info.name = r.label = p.macroName(n);
    } else if (parts[0] == "lfo" && parts.size() >= 4) {
        const int lfo = parts[2].toInt(), n = parts[3].toInt();
        const auto it = std::find_if(p.lfos.begin(), p.lfos.end(), [lfo](const Lfo& l) { return l.id == lfo; });
        if (it == p.lfos.end() || n < 0 || n >= int(it->values.size())) return r;
        r.value = &it->values[size_t(n)];
        r.info = modulation::lfoParams()[size_t(n)];
        r.label = QStringLiteral("LFO %1 · %2").arg(it - p.lfos.begin() + 1).arg(r.info.name);
    }
    return r;
}

} // namespace halfstar
