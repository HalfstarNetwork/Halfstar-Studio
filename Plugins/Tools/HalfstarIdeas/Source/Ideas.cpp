#include "Ideas.h"
#include "KeyChange.h"
#include "audio/SampleAnalysis.h"
#include "core/App.h"
#include "core/Arranging.h"
#include "core/ProjectStore.h"
#include "core/Section.h"
#include "core/TrackFiles.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <algorithm>
#include <set>

namespace halfstar::ideas {

QString folder() { return App::userDir() + QStringLiteral("/Ideas"); }
static QString pathOf(const QString& name) { return QStringLiteral("%1/%2/%2.hsidea").arg(folder(), ProjectStore::sanitize(name)); }
QString listenPath(const QString& name) { return QFileInfo(pathOf(name)).absolutePath() + QStringLiteral("/Listen.wav"); }
bool exists(const QString& name) { return QFileInfo::exists(pathOf(name)); }

QStringList list() {
    std::vector<std::pair<QDateTime, QString>> all;
    for (const QFileInfo& d : QDir(folder()).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot))
        if (const QFileInfo f(pathOf(d.fileName())); f.exists()) all.push_back({ f.lastModified(), d.fileName() });
    std::sort(all.begin(), all.end(), [](const auto& a, const auto& b) { return a.first != b.first ? a.first > b.first : a.second < b.second; });
    QStringList out;
    for (const auto& [when, name] : all) out << name;
    return out;
}

bool only(const Project& p, Project& out) {
    p.copyTo(out);
    const int from = p.loopStart, length = section::length(p), to = from + length;
    arranging::splitAt(out, from);
    arranging::splitAt(out, to);
    std::erase_if(out.clips, [&](const Clip& c) { return c.muted || c.start < from || c.start >= to; });
    // The tracks that play there, those that play their notes too, the buses they go through and their outputs
    std::set<int> kept;
    for (const Clip& c : out.clips) if (c.type != ClipType::Automation && c.track != MASTER_ID) kept.insert(c.track);
    if (kept.empty()) return false;
    for (size_t before = 0; before != kept.size();) {
        before = kept.size();
        for (const Track& t : out.tracks) {
            if (kept.count(t.notesFrom) || (t.outputOf && kept.count(t.outputOf))) kept.insert(t.id);
            if (!kept.count(t.id)) continue;
            if (t.output > 0) kept.insert(t.output);
            for (const Send& s : t.sends) kept.insert(s.target);
        }
    }
    kept.erase(0);
    std::vector<int> gone;
    for (const Track& t : out.tracks) if (!kept.count(t.id)) gone.push_back(t.id);
    for (const int t : gone) out.removeTrack(t);
    std::erase_if(out.clips, [&](const Clip& c) { return !kept.count(c.track); });
    for (Clip& c : out.clips) c.start -= from;
    for (Track& t : out.tracks) { t.solo = false; t.frozen.clear(); t.frozenKey.clear(); }
    out.bpm = p.tempoAt(from);
    out.tempos.clear();
    out.loopStart = 0;
    out.loopEnd = length;
    out.master.effects.clear();
    out.mixes.clear();
    out.mix = 0;
    out.macros = {};
    out.midiLinks.clear();
    out.markers.clear();
    out.lyrics.clear();
    out.reference.clear();
    out.removeUnusedPatterns();
    out.pruneLinks();
    return true;
}

bool save(const Project& p, const QString& name, QString* error) {
    const QString path = pathOf(name), place = QFileInfo(path).absolutePath();
    Project own;
    if (!only(p, own)) { if (error) *error = QStringLiteral("Nothing plays in the loop section."); return false; }
    if (!QDir().mkpath(place)) { if (error) *error = QStringLiteral("Could not create the folder of the idea."); return false; }
    own.title = QFileInfo(path).completeBaseName();
    ProjectStore::collectSamples(own, place);
    QDir(place).rmdir(QStringLiteral("Audio"));       // when it has no sounds
    return own.save(path, error);
}

bool trash(const QString& name) { return exists(name) && QFile::moveToTrash(QFileInfo(pathOf(name)).absolutePath()); }
bool load(const QString& name, Project& into, QString* error) { return into.load(pathOf(name), error); }

int add(Project& p, Project& from, int at, bool inKey) {
    if (p.clips.empty()) {
        p.bpm = from.bpm;
        p.tempos.clear();
        p.meter = from.meter;
        p.scaleRoot = from.scaleRoot;
        p.scale = from.scale;
        p.tuning = from.tuning;
        at = 0;
    } else if (inKey && from.scale != ScaleType::None && p.scale != ScaleType::None) {
        keychange::Change change;
        change.by = analysis::semitonesTo({ from.scaleRoot, from.scale, 1, 1 }, p.scaleRoot, p.scale);
        for (const Track& t : from.tracks) {
            if (!keychange::melodic(t)) continue;
            // A recording that has no key is a rhythm
            const auto sung = std::find_if(from.clips.begin(), from.clips.end(), [&](const Clip& c) { return c.track == t.id && c.type == ClipType::Audio; });
            if (t.kind == TrackKind::Audio) {
                const SamplePtr s = sung == from.clips.end() ? nullptr : SampleCache::instance().get(sung->audioPath);
                const auto key = s ? analysis::key(*s) : analysis::Key {};
                if (!key.valid() || key.melodic < 0.65f) continue;
            }
            change.tracks.insert(t.id);
        }
        keychange::apply(from, change);
    }
    trackfiles::Moved moved;
    const int first = trackfiles::add(p, from, &moved);
    if (!first) return 0;
    std::map<int, int> patterns;
    for (const Pattern& pat : from.patterns) {
        Pattern copy = pat;
        copy.id = patterns[pat.id] = p.newId();
        p.patterns.push_back(std::move(copy));
    }
    // A bus that the song already had keeps its own automation
    std::set<int> added;
    for (const auto& [was, is] : moved.settings) if (was.startsWith(QLatin1String("tr/"))) added.insert(is.section(QLatin1Char('/'), 1, 1).toInt());
    for (Clip c : from.clips) {
        const auto track = moved.tracks.find(c.track);
        if (track == moved.tracks.end()) continue;
        if (c.type == ClipType::Automation) {
            c.paramId = moved.param(c.paramId);
            if (c.paramId.isEmpty() || !added.count(track->second)) continue;
        }
        c.id = p.newId();
        c.track = track->second;
        c.start += at;
        if (c.type == ClipType::Notes) c.patternId = patterns[c.patternId];
        p.clips.push_back(std::move(c));
    }
    for (Track& t : p.tracks) if (added.count(t.id)) { for (QString& lane : t.automation) lane = moved.param(lane); t.automation.removeAll(QString()); }
    p.removeUnusedPatterns();
    ++p.structureVersion;
    return first;
}

} // namespace halfstar::ideas
