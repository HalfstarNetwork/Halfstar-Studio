#include "Project.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <algorithm>

namespace halfstar {

static const char* kNoteNames[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

QString noteName(int key) {
    // Convention « C5 = Do central » (MIDI 60), familière aux beatmakers
    return QString("%1%2").arg(kNoteNames[((key % 12) + 12) % 12]).arg(key / 12);
}

QString scaleName(ScaleType s) {
    switch (s) {
    case ScaleType::None: return QStringLiteral("Aucune");
    case ScaleType::Minor: return QStringLiteral("Mineure");
    case ScaleType::Major: return QStringLiteral("Majeure");
    case ScaleType::HarmonicMinor: return QStringLiteral("Mineure harmonique");
    case ScaleType::Phrygian: return QStringLiteral("Phrygienne");
    case ScaleType::Dorian: return QStringLiteral("Dorienne");
    case ScaleType::MinorPentatonic: return QStringLiteral("Penta. mineure");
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
    // Couleurs volontairement désaturées : lisibles sans être criardes
    static const QColor c[] = {
        QColor("#d0697a"), QColor("#cf8a5c"), QColor("#c9b25e"), QColor("#73b07f"),
        QColor("#5aa8a0"), QColor("#5f93c9"), QColor("#7f86cf"), QColor("#a07fc9"),
        QColor("#c77fa8"), QColor("#93ad62"), QColor("#5aa3b8"), QColor("#b88a7a"),
    };
    return c[((i % 12) + 12) % 12];
}

Project::Project() { clear(); }

void Project::clear() {
    title = QStringLiteral("Sans titre");
    bpm = 140.0;
    songMode = false;
    scaleRoot = 9;
    scale = ScaleType::Minor;
    loopStart = loopEnd = 0;
    channels.clear();
    patterns.clear();
    clips.clear();
    lanes.clear();
    mixer.clear();
    nextId = 1;

    MixerTrack master;
    master.name = QStringLiteral("Master");
    master.color = QColor("#dee2e6");
    master.output = -1;
    EffectSlot lim;
    lim.uid = newId();
    lim.type = EffectType::Limiter;
    lim.params = defaultValues(effectParams(EffectType::Limiter));
    master.effects.push_back(lim);
    mixer.push_back(master);
    for (int i = 1; i <= DEFAULT_INSERT_TRACKS; ++i) {
        MixerTrack t;
        t.name = QStringLiteral("Piste %1").arg(i);
        t.color = paletteColor(i - 1);
        mixer.push_back(t);
    }
    for (int i = 0; i < 12; ++i) {
        Lane l;
        l.name = QStringLiteral("Piste %1").arg(i + 1);
        l.color = paletteColor(i);
        lanes.push_back(l);
    }
    addPattern();
    ++structureVersion;
}

Channel* Project::channel(int id) {
    for (auto& c : channels) if (c.id == id) return &c;
    return nullptr;
}
const Channel* Project::channel(int id) const {
    for (auto& c : channels) if (c.id == id) return &c;
    return nullptr;
}
int Project::channelIndex(int id) const {
    for (size_t i = 0; i < channels.size(); ++i) if (channels[i].id == id) return int(i);
    return -1;
}
Pattern* Project::pattern(int id) {
    for (auto& p : patterns) if (p.id == id) return &p;
    return nullptr;
}
Clip* Project::clip(int id) {
    for (auto& c : clips) if (c.id == id) return &c;
    return nullptr;
}
EffectSlot* Project::effect(int track, int uid) {
    if (track < 0 || track >= int(mixer.size())) return nullptr;
    for (auto& e : mixer[size_t(track)].effects) if (e.uid == uid) return &e;
    return nullptr;
}

int Project::firstFreeMixerTrack() const {
    for (int t = 1; t < int(mixer.size()); ++t) {
        bool used = false;
        for (auto& c : channels) if (c.mixerTrack == t) { used = true; break; }
        for (auto& l : lanes) if (l.mixerTrack == t) { used = true; break; }
        if (!used) return t;
    }
    return 1;
}

Channel& Project::addChannel(InstrumentType type, const QString& name) {
    Channel c;
    c.id = newId();
    c.type = type;
    c.name = name;
    c.color = paletteColor(int(channels.size()));
    c.params = defaultValues(instrumentParams(type));
    c.mixerTrack = firstFreeMixerTrack();
    if (c.mixerTrack > 0 && c.mixerTrack < int(mixer.size()))
        mixer[size_t(c.mixerTrack)].name = name;
    channels.push_back(c);
    ++structureVersion;
    return channels.back();
}

void Project::removeChannel(int id) {
    channels.erase(std::remove_if(channels.begin(), channels.end(), [id](const Channel& c) { return c.id == id; }),
                   channels.end());
    for (auto& p : patterns) p.notes.erase(id);
    ++structureVersion;
}

Pattern& Project::addPattern() {
    Pattern p;
    p.id = newId();
    p.name = QStringLiteral("Pattern %1").arg(patterns.size() + 1);
    p.color = paletteColor(int(patterns.size()) + 5);
    patterns.push_back(p);
    return patterns.back();
}

int Project::songLengthTicks() const {
    int end = 0;
    for (auto& c : clips) end = std::max(end, c.start + c.length);
    return ((end + TICKS_PER_BAR - 1) / TICKS_PER_BAR) * TICKS_PER_BAR;
}

void Project::setupTemplate(const QString& kitDir) {
    clear();
    title = QStringLiteral("Nouvelle prod");
    auto addDrum = [&](const QString& name, const QString& file) -> Channel& {
        Channel& c = addChannel(InstrumentType::Sampler, name);
        c.samplePath = QDir(kitDir).filePath(file);
        return c;
    };
    // Attention : addChannel()/addPattern() agrandissent les vecteurs, on ne garde que des identifiants
    const int kick = addDrum(QStringLiteral("Kick"), QStringLiteral("Kick.wav")).id;
    const int clap = addDrum(QStringLiteral("Clap"), QStringLiteral("Clap.wav")).id;
    const int hat = addDrum(QStringLiteral("Hi-hat"), QStringLiteral("Hat fermé.wav")).id;
    const int ohat = addDrum(QStringLiteral("Open hat"), QStringLiteral("Hat ouvert.wav")).id;
    const int b808 = addChannel(InstrumentType::Bass808, QStringLiteral("808")).id;
    const int keys = addChannel(InstrumentType::Synth, QStringLiteral("Mélodie")).id;
    for (auto& [idx, v] : synthPresets()[0].values) channel(keys)->params[size_t(idx)] = v;
    channel(keys)->volume = 0.65f;
    channel(hat)->volume = 0.6f;
    channel(ohat)->volume = 0.6f;

    // Rythme trap/drill de base : kick, clap sur le 3e temps, hi-hats en croches
    const int beatId = patterns.front().id;
    {
        Pattern& p = patterns.front();
        p.name = QStringLiteral("Beat");
        auto step = [](int s) { return s * TICKS_PER_STEP; };
        for (int s : { 0, 7, 10 }) p.notes[kick].push_back({ step(s), TICKS_PER_STEP, 60, 0.9f, 1, false });
        p.notes[clap].push_back({ step(8), TICKS_PER_STEP, 60, 0.85f, 1, false });
        for (int s = 0; s < 16; s += 2) {
            Note n { step(s), TICKS_PER_STEP, 60, s % 4 == 0 ? 0.8f : 0.6f, 1, false };
            if (s == 14) n.roll = 3; // petit roll en fin de mesure
            p.notes[hat].push_back(n);
        }
        p.notes[ohat].push_back({ step(6), TICKS_PER_STEP, 60, 0.6f, 1, false });
    }

    const int meloId = addPattern().id;
    {
        Pattern& melo = *pattern(meloId);
        melo.name = QStringLiteral("Mélodie + 808");
        melo.lengthSteps = 64;
        // Petite suite d'accords en La mineur : Am - F - C - G (arpèges)
        const int chords[4][3] = { { 57, 60, 64 }, { 53, 57, 60 }, { 48, 52, 55 }, { 55, 59, 62 } };
        for (int bar = 0; bar < 4; ++bar)
            for (int i = 0; i < 8; ++i)
                melo.notes[keys].push_back({ bar * TICKS_PER_BAR + i * 2 * TICKS_PER_STEP, 2 * TICKS_PER_STEP,
                                             chords[bar][i % 3] + (i >= 3 && i < 6 ? 12 : 0), 0.7f, 1, false });
        const int roots[4] = { 33, 29, 36, 31 };
        for (int bar = 0; bar < 4; ++bar) {
            melo.notes[b808].push_back({ bar * TICKS_PER_BAR, 6 * TICKS_PER_STEP, roots[bar], 0.9f, 1, false });
            melo.notes[b808].push_back({ bar * TICKS_PER_BAR + 7 * TICKS_PER_STEP, 3 * TICKS_PER_STEP, roots[bar], 0.85f, 1, false });
            melo.notes[b808].push_back({ bar * TICKS_PER_BAR + 10 * TICKS_PER_STEP, 6 * TICKS_PER_STEP, roots[bar] + 12, 0.85f, 1, true });
        }
    }

    lanes[0].name = QStringLiteral("Batterie");
    lanes[1].name = QStringLiteral("Mélodie");
    lanes[2].name = QStringLiteral("Voix");
    lanes[2].mixerTrack = firstFreeMixerTrack();
    mixer[size_t(lanes[2].mixerTrack)].name = QStringLiteral("Voix");
    for (int bar = 0; bar < 8; ++bar) {
        Clip c; c.id = newId(); c.type = ClipType::Pattern; c.lane = 0; c.patternId = beatId;
        c.start = bar * TICKS_PER_BAR; c.length = TICKS_PER_BAR;
        clips.push_back(c);
    }
    for (int i = 0; i < 2; ++i) {
        Clip c; c.id = newId(); c.type = ClipType::Pattern; c.lane = 1; c.patternId = meloId;
        c.start = i * 4 * TICKS_PER_BAR; c.length = 4 * TICKS_PER_BAR;
        clips.push_back(c);
    }
    ++structureVersion;
}

// ---------------------------------------------------------------------------
// Sérialisation JSON
// ---------------------------------------------------------------------------
static QJsonArray floatsToJson(const std::vector<float>& v) {
    QJsonArray a;
    for (float f : v) a.append(double(f));
    return a;
}
static std::vector<float> floatsFromJson(const QJsonValue& val, const std::vector<ParamInfo>& infos) {
    std::vector<float> v = defaultValues(infos);
    QJsonArray a = val.toArray();
    if (infos.empty()) { for (auto x : a) v.push_back(float(x.toDouble())); return v; }
    for (int i = 0; i < a.size() && i < int(v.size()); ++i) v[size_t(i)] = float(a[i].toDouble());
    return v;
}

QJsonObject Project::toJson() const {
    QJsonObject o;
    o["format"] = "halfstar-studio";
    o["version"] = 1;
    o["title"] = title;
    o["bpm"] = bpm;
    o["songMode"] = songMode;
    o["scaleRoot"] = scaleRoot;
    o["scale"] = int(scale);
    o["loopStart"] = loopStart;
    o["loopEnd"] = loopEnd;
    o["nextId"] = nextId;

    QJsonArray chs;
    for (auto& c : channels) {
        QJsonObject j;
        j["id"] = c.id; j["name"] = c.name; j["type"] = int(c.type); j["color"] = c.color.name();
        j["mixer"] = c.mixerTrack; j["volume"] = c.volume; j["pan"] = c.pan; j["muted"] = c.muted;
        j["params"] = floatsToJson(c.params);
        if (!c.samplePath.isEmpty()) j["sample"] = c.samplePath;
        if (!c.slicePoints.empty()) j["slices"] = floatsToJson(c.slicePoints);
        if (!c.pluginPath.isEmpty()) {
            j["plugin"] = c.pluginPath; j["pluginName"] = c.pluginName;
            j["pluginState"] = QString::fromLatin1(c.pluginState.toBase64());
        }
        chs.append(j);
    }
    o["channels"] = chs;

    QJsonArray pats;
    for (auto& p : patterns) {
        QJsonObject j;
        j["id"] = p.id; j["name"] = p.name; j["color"] = p.color.name();
        j["steps"] = p.lengthSteps; j["swing"] = p.swing;
        QJsonObject notes;
        for (auto& [cid, list] : p.notes) {
            if (list.empty()) continue;
            QJsonArray a;
            for (auto& n : list) {
                QJsonArray na { n.start, n.length, n.key, double(n.velocity), n.roll, n.slide ? 1 : 0 };
                a.append(na);
            }
            notes[QString::number(cid)] = a;
        }
        j["notes"] = notes;
        pats.append(j);
    }
    o["patterns"] = pats;

    QJsonArray lns;
    for (auto& l : lanes) {
        QJsonObject j; j["name"] = l.name; j["color"] = l.color.name(); j["mixer"] = l.mixerTrack; j["muted"] = l.muted;
        lns.append(j);
    }
    o["lanes"] = lns;

    QJsonArray cls;
    for (auto& c : clips) {
        QJsonObject j;
        j["id"] = c.id; j["type"] = int(c.type); j["lane"] = c.lane; j["start"] = c.start;
        j["length"] = c.length; j["offset"] = c.offset;
        switch (c.type) {
        case ClipType::Pattern: j["pattern"] = c.patternId; break;
        case ClipType::Audio:
            j["audio"] = c.audioPath; j["tempoSync"] = c.tempoSync; j["sourceBpm"] = c.sourceBpm;
            j["gain"] = c.gain; j["pitch"] = c.pitch; break;
        case ClipType::Automation: {
            j["param"] = c.paramId; j["paramName"] = c.paramName;
            QJsonArray pts;
            for (auto& p : c.points) pts.append(QJsonArray { p.tick, double(p.value) });
            j["points"] = pts;
            break;
        }
        }
        cls.append(j);
    }
    o["clips"] = cls;

    QJsonArray mx;
    for (auto& t : mixer) {
        QJsonObject j;
        j["name"] = t.name; j["color"] = t.color.name(); j["volume"] = t.volume; j["pan"] = t.pan;
        j["muted"] = t.muted; j["solo"] = t.solo; j["output"] = t.output;
        QJsonArray fx;
        for (auto& e : t.effects) {
            QJsonObject f;
            f["uid"] = e.uid; f["type"] = int(e.type); f["bypass"] = e.bypass; f["params"] = floatsToJson(e.params);
            if (!e.pluginPath.isEmpty()) {
                f["plugin"] = e.pluginPath; f["pluginName"] = e.pluginName;
                f["pluginState"] = QString::fromLatin1(e.pluginState.toBase64());
            }
            fx.append(f);
        }
        j["effects"] = fx;
        mx.append(j);
    }
    o["mixer"] = mx;
    return o;
}

bool Project::fromJson(const QJsonObject& o) {
    if (o["format"].toString() != "halfstar-studio") return false;
    channels.clear(); patterns.clear(); lanes.clear(); clips.clear(); mixer.clear();
    title = o["title"].toString(QStringLiteral("Sans titre"));
    bpm = std::clamp(o["bpm"].toDouble(140), 20.0, 400.0);
    songMode = o["songMode"].toBool();
    scaleRoot = o["scaleRoot"].toInt(9);
    scale = ScaleType(std::clamp(o["scale"].toInt(1), 0, int(ScaleType::Count) - 1));
    loopStart = o["loopStart"].toInt(); loopEnd = o["loopEnd"].toInt();
    nextId = o["nextId"].toInt(1);

    for (auto v : o["channels"].toArray()) {
        QJsonObject j = v.toObject();
        Channel c;
        c.id = j["id"].toInt(); c.name = j["name"].toString();
        c.type = InstrumentType(std::clamp(j["type"].toInt(), 0, 3));
        c.color = QColor(j["color"].toString()); c.mixerTrack = j["mixer"].toInt(1);
        c.volume = float(j["volume"].toDouble(0.8)); c.pan = float(j["pan"].toDouble());
        c.muted = j["muted"].toBool();
        c.params = floatsFromJson(j["params"], instrumentParams(c.type));
        c.samplePath = j["sample"].toString();
        for (auto s : j["slices"].toArray()) c.slicePoints.push_back(float(s.toDouble()));
        c.pluginPath = j["plugin"].toString(); c.pluginName = j["pluginName"].toString();
        c.pluginState = QByteArray::fromBase64(j["pluginState"].toString().toLatin1());
        channels.push_back(c);
    }
    for (auto v : o["patterns"].toArray()) {
        QJsonObject j = v.toObject();
        Pattern p;
        p.id = j["id"].toInt(); p.name = j["name"].toString(); p.color = QColor(j["color"].toString());
        p.lengthSteps = std::clamp(j["steps"].toInt(16), 1, 1024); p.swing = float(j["swing"].toDouble());
        QJsonObject notes = j["notes"].toObject();
        for (auto it = notes.begin(); it != notes.end(); ++it) {
            auto& list = p.notes[it.key().toInt()];
            for (auto nv : it.value().toArray()) {
                QJsonArray a = nv.toArray();
                Note n;
                n.start = a[0].toInt(); n.length = std::max(1, a[1].toInt()); n.key = a[2].toInt();
                n.velocity = float(a[3].toDouble(0.8)); n.roll = std::max(1, a[4].toInt(1)); n.slide = a[5].toInt() != 0;
                list.push_back(n);
            }
        }
        patterns.push_back(p);
    }
    for (auto v : o["lanes"].toArray()) {
        QJsonObject j = v.toObject();
        Lane l; l.name = j["name"].toString(); l.color = QColor(j["color"].toString());
        l.mixerTrack = j["mixer"].toInt(); l.muted = j["muted"].toBool();
        lanes.push_back(l);
    }
    for (auto v : o["clips"].toArray()) {
        QJsonObject j = v.toObject();
        Clip c;
        c.id = j["id"].toInt(); c.type = ClipType(std::clamp(j["type"].toInt(), 0, 2));
        c.lane = j["lane"].toInt(); c.start = j["start"].toInt(); c.length = std::max(1, j["length"].toInt());
        c.offset = j["offset"].toInt();
        c.patternId = j["pattern"].toInt(-1);
        c.audioPath = j["audio"].toString(); c.tempoSync = j["tempoSync"].toBool(true);
        c.sourceBpm = j["sourceBpm"].toDouble(); c.gain = float(j["gain"].toDouble(1)); c.pitch = float(j["pitch"].toDouble());
        c.paramId = j["param"].toString(); c.paramName = j["paramName"].toString();
        for (auto pv : j["points"].toArray()) {
            QJsonArray a = pv.toArray();
            c.points.push_back({ a[0].toInt(), float(a[1].toDouble()) });
        }
        clips.push_back(c);
    }
    for (auto v : o["mixer"].toArray()) {
        QJsonObject j = v.toObject();
        MixerTrack t;
        t.name = j["name"].toString(); t.color = QColor(j["color"].toString());
        t.volume = float(j["volume"].toDouble(0.8)); t.pan = float(j["pan"].toDouble());
        t.muted = j["muted"].toBool(); t.solo = j["solo"].toBool(); t.output = j["output"].toInt();
        for (auto fv : j["effects"].toArray()) {
            QJsonObject f = fv.toObject();
            EffectSlot e;
            e.uid = f["uid"].toInt();
            e.type = EffectType(std::clamp(f["type"].toInt(), 0, int(EffectType::Count) - 1));
            e.bypass = f["bypass"].toBool();
            e.params = floatsFromJson(f["params"], effectParams(e.type));
            e.pluginPath = f["plugin"].toString(); e.pluginName = f["pluginName"].toString();
            e.pluginState = QByteArray::fromBase64(f["pluginState"].toString().toLatin1());
            t.effects.push_back(e);
        }
        mixer.push_back(t);
    }
    if (mixer.empty()) { MixerTrack m; m.name = "Master"; m.output = -1; mixer.push_back(m); }
    mixer[0].output = -1;
    while (lanes.size() < 8) { Lane l; l.name = QStringLiteral("Piste %1").arg(lanes.size() + 1); l.color = paletteColor(int(lanes.size())); lanes.push_back(l); }
    if (patterns.empty()) addPattern();
    // Garantit des identifiants uniques
    int maxId = 0;
    for (auto& c : channels) maxId = std::max(maxId, c.id);
    for (auto& p : patterns) maxId = std::max(maxId, p.id);
    for (auto& c : clips) maxId = std::max(maxId, c.id);
    for (auto& t : mixer) for (auto& e : t.effects) maxId = std::max(maxId, e.uid);
    nextId = std::max(nextId, maxId + 1);
    ++structureVersion;
    return true;
}

bool Project::save(const QString& path, QString* err) const {
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (err) *err = f.errorString();
        return false;
    }
    f.write(QJsonDocument(toJson()).toJson(QJsonDocument::Indented));
    return true;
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
    if (!fromJson(doc.object())) {
        if (err) *err = QStringLiteral("Ce fichier n'est pas un projet Halfstar Studio.");
        return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
// Paramètres génériques
// ---------------------------------------------------------------------------
ParamInfo volumeInfo() {
    ParamInfo p; p.name = QStringLiteral("Volume"); p.min = 0; p.max = 1; p.def = 0.8f; p.unit = "%";
    return p;
}
ParamInfo panInfo() {
    ParamInfo p; p.name = QStringLiteral("Panoramique"); p.min = -1; p.max = 1; p.def = 0; p.unit = "%";
    return p;
}

ParamRef resolveParam(Project& p, const QString& id) {
    ParamRef r;
    const QStringList parts = id.split('/');
    if (parts.size() < 3) return r;
    if (parts[0] == "ch") {
        Channel* c = p.channel(parts[1].toInt());
        if (!c) return r;
        if (parts[2] == "vol") { r.value = &c->volume; r.info = volumeInfo(); }
        else if (parts[2] == "pan") { r.value = &c->pan; r.info = panInfo(); }
        else if (parts[2] == "p" && parts.size() >= 4) {
            int n = parts[3].toInt();
            const auto& infos = instrumentParams(c->type);
            if (n < 0 || n >= int(infos.size()) || n >= int(c->params.size())) return r;
            r.value = &c->params[size_t(n)]; r.info = infos[size_t(n)];
        }
        if (r.value) r.label = c->name + " · " + r.info.name;
    } else if (parts[0] == "mx") {
        int t = parts[1].toInt();
        if (t < 0 || t >= int(p.mixer.size())) return r;
        auto& tr = p.mixer[size_t(t)];
        if (parts[2] == "vol") { r.value = &tr.volume; r.info = volumeInfo(); }
        else if (parts[2] == "pan") { r.value = &tr.pan; r.info = panInfo(); }
        if (r.value) r.label = tr.name + " · " + r.info.name;
    } else if (parts[0] == "fx" && parts.size() >= 4) {
        int t = parts[1].toInt();
        EffectSlot* e = p.effect(t, parts[2].toInt());
        if (!e) return r;
        int n = parts[3].toInt();
        const auto& infos = effectParams(e->type);
        if (n < 0 || n >= int(infos.size()) || n >= int(e->params.size())) return r;
        r.value = &e->params[size_t(n)]; r.info = infos[size_t(n)];
        r.label = p.mixer[size_t(t)].name + " · " + effectName(e->type) + " · " + r.info.name;
    }
    return r;
}

} // namespace halfstar
