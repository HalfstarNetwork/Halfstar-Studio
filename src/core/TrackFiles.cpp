#include "TrackFiles.h"
#include "App.h"
#include "Chains.h"
#include "Groups.h"
#include "Layers.h"
#include "ProjectStore.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <algorithm>
#include <map>
#include <set>

namespace halfstar::trackfiles {

QString folder() { return App::userDir() + QStringLiteral("/Tracks"); }

static QString pathOf(const QString& name) {
    return QStringLiteral("%1/%2/%2.hstrack").arg(folder(), ProjectStore::sanitize(name));
}

QStringList list() {
    QStringList out;
    for (const QFileInfo& d : QDir(folder()).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::IgnoreCase))
        if (QFileInfo::exists(pathOf(d.fileName()))) out << d.fileName();
    return out;
}

bool exists(const QString& name) { return QFileInfo::exists(pathOf(name)); }

void only(const Project& p, int id, Project& out) {
    p.copyTo(out, false);
    std::set<int> kept { id };
    for (const int t : groups::members(p, id)) kept.insert(t);
    for (const int t : std::set<int>(kept)) for (const int l : layers::of(p, t)) kept.insert(l);
    for (const int t : std::set<int>(kept)) if (const Track* track = p.track(t)) for (const Send& s : track->sends) kept.insert(s.target);
    // The other outputs of an instrument go with it
    for (const Track& t : p.tracks) if (t.outputOf && kept.count(t.outputOf)) kept.insert(t.id);
    out.clips.clear();
    out.mixes.clear();
    out.mix = 0;
    out.master.effects.clear();
    out.macros = {};
    out.midiLinks.clear();
    out.markers.clear();
    out.lyrics.clear();
    out.reference.clear();
    std::vector<int> gone;
    for (const Track& t : out.tracks) if (!kept.count(t.id)) gone.push_back(t.id);
    for (const int t : gone) out.removeTrack(t);
    for (Track& t : out.tracks) {
        t.muted = t.solo = false;
        t.frozen.clear();
        t.frozenKey.clear();
        t.automation.clear();
    }
    out.pruneLinks();
}

bool save(const Project& p, int track, const QString& name, QString* error) {
    const QString path = pathOf(name), place = QFileInfo(path).absolutePath();
    if (!QDir().mkpath(place)) { if (error) *error = QStringLiteral("Could not create the folder of the track."); return false; }
    Project own;
    only(p, track, own);
    own.title = QFileInfo(path).completeBaseName();
    ProjectStore::collectSamples(own, place);
    QDir(place).rmdir(QStringLiteral("Audio"));       // when it has no sounds
    return own.save(path, error);
}

bool trash(const QString& name) { return exists(name) && QFile::moveToTrash(QFileInfo(pathOf(name)).absolutePath()); }
bool load(const QString& name, Project& into, QString* error) { return into.load(pathOf(name), error); }

QString Moved::param(const QString& id) const {
    for (const auto& [was, is] : settings) {
        if (!id.startsWith(was)) continue;
        QString rest = id.mid(was.size());
        if (rest.startsWith(QLatin1String("send/"))) {      // the bus has another number too
            const auto bus = tracks.find(rest.mid(5).toInt());
            if (bus == tracks.end()) return {};
            rest = QStringLiteral("send/%1").arg(bus->second);
        }
        return is + rest;
    }
    return {};
}

int add(Project& p, const Project& from, Moved* moved) {
    const bool onlyBuses = std::all_of(from.tracks.begin(), from.tracks.end(), [](const Track& t) { return t.kind == TrackKind::Bus; });
    std::map<int, int> ids;             // of the file -> of the project
    std::vector<int> added;
    std::vector<std::pair<QString, QString>> places;       // where a setting was, where it is now
    for (const Track& t : from.tracks) {
        if (t.kind == TrackKind::Bus && !t.group && !t.outputOf && !onlyBuses) {
            const auto same = std::find_if(p.tracks.begin(), p.tracks.end(), [&](const Track& o) { return o.kind == TrackKind::Bus && !o.group && !o.outputOf && o.name.compare(t.name, Qt::CaseInsensitive) == 0; });
            if (same != p.tracks.end()) { ids[t.id] = same->id; continue; }
        }
        Track copy = t;
        copy.id = ids[t.id] = p.newId();
        copy.name = p.uniqueTrackName(t.name);
        places.push_back({ QStringLiteral("tr/%1/").arg(t.id), QStringLiteral("tr/%1/").arg(copy.id) });
        for (EffectSlot& e : copy.effects) {
            const int uid = p.newId();
            places.push_back({ QStringLiteral("fx/%1/%2/").arg(t.id).arg(e.uid), QStringLiteral("fx/%1/%2/").arg(copy.id).arg(uid) });
            e.uid = uid;
            chains::tuneToProject(e, p);
        }
        for (NoteSlot& s : copy.noteEffects) {
            const int uid = p.newId();
            places.push_back({ QStringLiteral("nf/%1/%2/").arg(t.id).arg(s.uid), QStringLiteral("nf/%1/%2/").arg(copy.id).arg(uid) });
            s.uid = uid;
        }
        p.insertTrack(int(p.tracks.size()), copy);
        added.push_back(copy.id);
    }
    if (added.empty()) return 0;
    const auto now = [&](int id) { const auto it = ids.find(id); return it == ids.end() ? 0 : it->second; };
    for (const int id : added) {
        Track& t = *p.track(id);
        if (t.output > 0) t.output = now(t.output) ? now(t.output) : MASTER_ID;
        for (Send& s : t.sends) s.target = now(s.target);
        std::erase_if(t.sends, [](const Send& s) { return !s.target; });
        t.notesFrom = now(t.notesFrom);
        if (t.source > 0) t.source = now(t.source);
        t.outputOf = now(t.outputOf);
        // A sidechain is the number of a track
        for (EffectSlot& e : t.effects) {
            const int i = sidechainParam(e.type);
            if (i < 0 || i >= int(e.params.size())) continue;
            const int number = int(e.params[size_t(i)]);
            const int source = number > 0 && number <= int(from.tracks.size()) ? now(from.tracks[size_t(number) - 1].id) : 0;
            e.params[size_t(i)] = float(source ? p.trackNumber(source) : 0);
        }
    }
    const Moved all { std::move(ids), std::move(places) };
    for (Lfo l : from.lfos) {
        l.param = all.param(l.param);
        if (l.param.isEmpty()) continue;
        l.id = p.newId();
        p.lfos.push_back(l);
    }
    if (moved) *moved = all;
    ++p.structureVersion;
    return added.front();
}

} // namespace halfstar::trackfiles
