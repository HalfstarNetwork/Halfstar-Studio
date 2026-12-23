#include "Freeze.h"
#include "PluginOutputs.h"
#include "App.h"
#include "audio/Sample.h"
#include "audio/SoundBank.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <algorithm>
#include <set>

namespace halfstar::freeze {

// The sound itself, wherever its file is: a project that is saved moves its sounds
static QString soundKey(const QString& path) {
    if (soundbank::isBank(path)) return QFileInfo(path).fileName();
    const SamplePtr s = SampleCache::instance().get(path);
    if (!s) return path;
    const QByteArray peaks(reinterpret_cast<const char*>(s->peaks.data()), qsizetype(s->peaks.size() * sizeof(float)));
    return QString::number(s->frames()) + QLatin1Char('/') + QString::fromLatin1(QCryptographicHash::hash(peaks, QCryptographicHash::Md5).toHex());
}

// A SoundFont is known by its size and its beginning: it can weigh a gigabyte
static QString bankKey(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return path;
    return QString::number(f.size()) + QLatin1Char('/') + QString::fromLatin1(QCryptographicHash::hash(f.read(1 << 16), QCryptographicHash::Md5).toHex());
}

static void describe(const Project& p, const QJsonObject& json, int id, std::set<int>& seen, QJsonArray& out) {
    if (!seen.insert(id).second) return;
    const Track* t = p.track(id);
    if (!t || id == MASTER_ID) return;
    QJsonObject own;
    for (const auto& v : json["tracks"].toArray()) if (v.toObject()["id"].toInt() == id) own = v.toObject();
    // What is only shown, and the mix: it is applied after the recording. The mix of the tracks that
    // drive a sidechain counts
    const bool root = seen.size() == 1;
    QStringList leftOut { "name", "color", "automation", "frozen", "frozenKey", "sends", "group", "folded", "input", "source", "written" };
    if (root) leftOut << "delay";      // of those that drive a sidechain, it is heard
    if (root) leftOut << "volume" << "pan" << "muted" << "solo" << "output";
    for (const QString& k : leftOut) own.remove(k);
    // The settings an effect is compared with are not heard; the sound given to it is
    QJsonArray effects = own["effects"].toArray();
    for (qsizetype i = 0; i < effects.size(); ++i) {
        QJsonObject e = effects[i].toObject();
        e.remove(QStringLiteral("other"));
        e.remove(QStringLiteral("onB"));
        if (e.contains("file") && i < qsizetype(t->effects.size())) e["file"] = soundKey(t->effects[size_t(i)].file);
        effects[i] = e;
    }
    own["effects"] = effects;
    if (!t->samplePath.isEmpty()) own["sample"] = t->type == InstrumentType::SoundFont ? bankKey(t->samplePath) : soundKey(t->samplePath);
    for (size_t i = 0; i < t->padSamples.size(); ++i) if (!t->padSamples[i].isEmpty()) own[QStringLiteral("pad%1").arg(i + 1)] = soundKey(t->padSamples[i]);
    for (size_t i = 0; i < t->padMore.size(); ++i) {
        QJsonArray sounds;
        for (const QString& f : t->padMore[i].sounds) sounds.append(soundKey(f));
        if (!sounds.isEmpty()) own[QStringLiteral("pad%1more").arg(i + 1)] = sounds;
    }
    out.append(own);

    std::set<int> patterns;
    const QString fader = QStringLiteral("tr/%1/").arg(id);
    const auto mix = [&](const QString& param) { return (root && (param == fader + QStringLiteral("vol") || param == fader + QStringLiteral("pan"))) || param.startsWith(fader + QStringLiteral("send/")); };
    // How much of each track reaches a bus, whoever sends it
    std::set<QString> sent;
    if (t->kind == TrackKind::Bus)
        for (const Track& from : p.tracks)
            for (const Send& s : from.sends) if (s.target == id) {
                sent.insert(QStringLiteral("tr/%1/send/%2").arg(from.id).arg(id));
                out.append(QJsonArray { from.id, s.level, s.pre });
            }
    for (const auto& v : json["clips"].toArray()) {
        QJsonObject c = v.toObject();
        const QString param = c["param"].toString();
        const bool layered = t->notesFrom && c["track"].toInt() == t->notesFrom && c.contains("pattern");
        if (!sent.count(param) && ((c["track"].toInt() != id && !layered) || mix(param))) continue;
        // The other takes are not heard, and the one that is has its place in the clip
        for (const char* k : { "name", "color", "takes", "take", "takeLength", "sung" }) c.remove(QLatin1String(k));
        if (c.contains("audio")) c["audio"] = soundKey(c["audio"].toString());
        if (c.contains("pattern")) patterns.insert(c["pattern"].toInt());
        out.append(c);
    }
    // Macros and LFOs that move its settings: all of them count then, one can move another
    const auto ours = [&](const QString& param) {
        if (sent.count(param)) return true;
        if (mix(param)) return false;
        return param.startsWith(fader) || param.startsWith(QStringLiteral("fx/%1/").arg(id)) || param.startsWith(QStringLiteral("nf/%1/").arg(id));
    };
    bool moved = std::any_of(p.lfos.begin(), p.lfos.end(), [&](const Lfo& l) { return ours(l.param); });
    for (const Macro& m : p.macros) moved |= std::any_of(m.targets.begin(), m.targets.end(), [&](const MacroTarget& t) { return ours(t.param); });
    if (moved) {
        out.append(json["macros"]);
        out.append(json["lfos"]);
        for (const auto& v : json["clips"].toArray())
            if (const QString param = v.toObject()["param"].toString(); param.startsWith(QLatin1String("macro/")) || param.startsWith(QLatin1String("lfo/"))) out.append(v);
    }
    for (const auto& pattern : p.patterns) if (patterns.count(pattern.id)) out.append(patternToJson(pattern));
    // What drives its effects from outside is a part of its sound
    for (const auto& e : t->effects)
        if (const int i = sidechainParam(e.type); i >= 0 && i < int(e.params.size()))
            if (const int source = int(e.params[size_t(i)]); source > 0 && source <= int(p.tracks.size())) describe(p, json, p.tracks[size_t(source - 1)].id, seen, out);
    if (t->kind == TrackKind::Bus)
        for (const auto& from : p.tracks)
            if (from.output == id || std::any_of(from.sends.begin(), from.sends.end(), [id](const Send& s) { return s.target == id; })) describe(p, json, from.id, seen, out);
}

// json: the project, without its patterns
static QString fingerprint(const Project& p, const QJsonObject& json, int track) {
    std::set<int> seen;
    QJsonArray all { json["bpm"], json["tempos"] };
    // Note effects follow the key of the song
    if (std::any_of(p.tracks.begin(), p.tracks.end(), [](const Track& t) { return !t.noteEffects.empty(); })) all.append(QJsonArray { json["scaleRoot"], json["scale"] });
    if (json.contains(QStringLiteral("tuning"))) all.append(json["tuning"]);
    describe(p, json, track, seen, all);
    return QString::fromLatin1(QCryptographicHash::hash(QJsonDocument(all).toJson(QJsonDocument::Compact), QCryptographicHash::Sha1).toHex());
}

static QJsonObject withoutPatterns(const Project& p) {
    Project copy;
    p.copyTo(copy, false);
    return copy.toJson();
}

QString fingerprint(const Project& p, int track) {
    Project copy;
    p.copyTo(copy);
    return fingerprint(copy, withoutPatterns(copy), track);
}

void thawLost(Project& p) {
    for (Track& t : p.tracks) if (!t.frozen.isEmpty() && !QFileInfo::exists(t.frozen)) { t.frozen.clear(); t.frozenKey.clear(); }
}

QStringList thawChanged(Project& p) {
    // Looked for in a copy: this takes time, and the sound does not wait
    Project copy;
    {
        auto g = p.lock();
        if (std::none_of(p.tracks.begin(), p.tracks.end(), [](const Track& t) { return !t.frozen.isEmpty(); })) return {};
        p.copyTo(copy);
    }
    const QJsonObject json = withoutPatterns(copy);
    std::set<int> changed;
    for (const Track& t : copy.tracks)
        if (!t.frozen.isEmpty() && (!QFileInfo::exists(t.frozen) || fingerprint(copy, json, t.id) != t.frozenKey)) changed.insert(t.id);
    QStringList names;
    if (changed.empty()) return names;
    auto g = p.lock();
    for (Track& t : p.tracks) {
        if (!changed.count(t.id)) continue;
        t.frozen.clear();
        t.frozenKey.clear();
        names << t.name;
        ++p.structureVersion;
    }
    return names;
}

bool track(int id, const std::function<bool(double)>& progress, QString* error) {
    auto& a = App::get();
    a.engine().storePluginStates();     // the plugins are about to be unloaded
    QString name, key;
    {
        auto g = a.project().lock();
        const Track* t = a.project().track(id);
        if (!t || id == MASTER_ID || t->kind == TrackKind::Bus || !t->frozen.isEmpty()) return false;
        if (!outputs::of(a.project(), id).empty()) {
            if (error) *error = QStringLiteral("Its other outputs play on tracks of their own.");      // they would be silent
            return false;
        }
        name = t->name;
    }
    key = fingerprint(a.project(), id);
    std::vector<float> L, R;
    AudioEngine::ExportOptions opt;
    opt.track = id;
    opt.trackL = &L;
    opt.trackR = &R;
    opt.tailSeconds = 8;
    if (!a.engine().exportSong(opt, progress, error)) return false;
    // The tail ends where nothing is heard any more
    size_t end = L.size();
    while (end > 0 && std::abs(L[end - 1]) < 1e-5f && std::abs(R[end - 1]) < 1e-5f) --end;
    L.resize(std::max<size_t>(end, 1));
    R.resize(L.size());
    name.replace(QRegularExpression(QStringLiteral("[^\\w\\- ]")), QStringLiteral("_"));
    const QString path = QDir(a.engine().recordingsDir()).filePath(QStringLiteral("Frozen %1 %2.wav").arg(name, key.left(8)));
    if (!SampleCache::writeWav(path, L.data(), R.data(), int(L.size()), int(a.engine().sampleRate()), 32, error)) return false;
    {
        auto g = a.project().lock();
        Track* t = a.project().track(id);
        if (!t) return false;
        t->frozen = path;
        t->frozenKey = key;
        ++a.project().structureVersion;
    }
    a.notifyChanged(true);
    a.commit(QStringLiteral("Freeze track"));
    return true;
}

void thaw(int id) {
    auto& a = App::get();
    {
        auto g = a.project().lock();
        Track* t = a.project().track(id);
        if (!t || t->frozen.isEmpty()) return;
        t->frozen.clear();
        t->frozenKey.clear();
        ++a.project().structureVersion;
    }
    a.notifyChanged(true);
    a.commit(QStringLiteral("Unfreeze track"));
}

} // namespace halfstar::freeze
