#include "ProjectFilesSelfTest.h"
#include "core/App.h"
#include "core/Extensions.h"
#include "core/Modulation.h"
#include "core/ProjectFiles.h"
#include "core/SongTags.h"
#include "core/ProjectStore.h"
#include "core/SongPicture.h"
#include "core/TrackFiles.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>

namespace halfstar {

int runProjectFilesSelfTest() {
    int failures = 0;
    auto check = [&](bool ok, const char* what) { fprintf(stderr, "%s %s\n", ok ? "PASS" : "FAIL", what); failures += !ok; };
    QTemporaryDir tmp;
    const QString root = tmp.path();
    auto wav = [&](const QString& name, int frames) {
        const QString path = root + QLatin1Char('/') + name;
        QDir().mkpath(QFileInfo(path).absolutePath());
        std::vector<float> x(size_t(frames), 0.f);
        for (int i = 0; i < frames; ++i) x[size_t(i)] = 0.5f * std::sin(float(i) * 0.05f);
        SampleCache::writeWav(path, x.data(), x.data(), frames, 48000);
        return path;
    };

    // The folder of the sounds was renamed, and another pack has a kick of the same name
    Project p;
    auto track = [&](const char* name, const QString& file) { Track& t = p.addTrack(TrackKind::Instrument, InstrumentType::Sampler, QLatin1String(name)); t.samplePath = root + QLatin1Char('/') + file; return t.id; };
    const int kick = track("Kick", QStringLiteral("Old/Drums/Kick.wav")), snare = track("Snare", QStringLiteral("Old/Drums/Snare.wav"));
    wav(QStringLiteral("Elsewhere/Kick.wav"), 100);
    const QString there = wav(QStringLiteral("New/Drums/KICK.wav"), 200);
    check(files::missing(p).size() == 2, "missing sounds are noticed");
    check(files::relink(p, { root }) == 1 && QDir::cleanPath(p.track(kick)->samplePath) == QDir::cleanPath(there), "a sound that moved is found, in the folder that looks like the old one");
    check(files::missing(p).size() == 1 && p.track(snare)->samplePath.endsWith(QStringLiteral("Old/Drums/Snare.wav")), "one that is nowhere keeps its place");

    // The sound of an effect is a sound of the project like the others
    {
        EffectSlot e;
        e.uid = p.newId();
        e.type = EffectType::Reverb;
        e.file = root + QStringLiteral("/Old/Hall.wav");
        p.track(kick)->effects.push_back(e);
        const QString hall = wav(QStringLiteral("New/Hall.wav"), 300);
        check(files::missing(p).size() == 2 && files::relink(p, { root }) == 1 && QDir::cleanPath(p.track(kick)->effects[0].file) == QDir::cleanPath(hall), "the sound of an effect is found again too");
    }

    // The picture of a song on the welcome screen
    {
        Project s;
        const int drums = s.addTrack(TrackKind::Instrument, InstrumentType::Sampler, QStringLiteral("Drums")).id, voice = s.addTrack(TrackKind::Audio, InstrumentType::Sampler, QStringLiteral("Voice")).id;
        s.addTrack(TrackKind::Bus, InstrumentType::Sampler, QStringLiteral("Bus"));
        check(SongPicture::of(s).length == 0, "an empty song has no picture");
        const int pattern = s.addNoteClip(drums, 0, 4 * TICKS_PER_BAR, TICKS_PER_BAR).patternId;
        Note low, high;
        low.key = 40;
        high.key = 52;
        high.start = PPQ;
        s.pattern(pattern)->notes = { low, high };
        Clip c;
        c.id = s.newId();
        c.type = ClipType::Audio;
        c.track = voice;
        c.start = TICKS_PER_BAR;
        s.clips.push_back(c);
        const SongPicture view = SongPicture::of(s);
        const auto notes = std::count_if(view.marks.begin(), view.marks.end(), [](const SongPicture::Mark& m) { return m.pitch >= 0; });
        check(view.rows == 2 && view.length == 4 * TICKS_PER_BAR && notes == 8 && view.marks[1].pitch == 0 && view.marks[2].pitch == 1 && view.marks.back().sound && view.marks.back().row == 1, "the picture of a song has its tracks, its clips and the notes that repeat");
    }

    // A template, then a project made with it, which lives without it
    const QString name = QStringLiteral("Selftest template");
    QDir(files::templatesDir() + QLatin1Char('/') + name).removeRecursively();
    QString err;
    p.bpm = 97;
    check(files::saveTemplate(p, name, &err) && files::templateExists(name), "save a template");
    files::loadUserTemplates();
    QString id;
    for (const auto& t : Extensions::get().templates) if (t.name == name) id = t.id;
    check(files::isUserTemplate(id), "it is in the list of templates");
    const QString made = ProjectStore::createProject(QStringLiteral("Selftest from template"), id, &err);
    QDir(files::templatesDir() + QLatin1Char('/') + name).removeRecursively();
    Project q;
    check(!made.isEmpty() && q.load(made, &err) && q.bpm == 97 && q.track(kick) && QFile::exists(q.track(kick)->samplePath) && q.track(kick)->effects.size() == 1 && QFile::exists(q.track(kick)->effects[0].file) && !q.track(kick)->effects[0].file.startsWith(root) && q.title == QStringLiteral("Selftest from template"),
          "a project made with it keeps its sounds when the template is gone");
    files::loadUserTemplates();
    check(!Extensions::get().projectTemplate(id), "a deleted template leaves the list");
    check(!files::trashTemplate(QStringLiteral("user:") + root + QStringLiteral("/New/x.hstudio"), &err) && QDir(root + QStringLiteral("/New")).exists(), "only templates can be deleted as templates");
    if (!made.isEmpty()) QDir(QFileInfo(made).absolutePath()).removeRecursively();

    // A track kept for other songs, with all that makes its sound
    {
        const QString kept = QStringLiteral("Selftest track");
        QDir(trackfiles::folder() + QLatin1Char('/') + kept).removeRecursively();
        const auto effect = [](Project& s, EffectType type) { EffectSlot e; e.uid = s.newId(); e.type = type; e.params = defaultValues(effectParams(type)); return e; };
        const QString sound = root + QStringLiteral("/kept.wav");
        const std::vector<float> wave(4800, 0.5f);
        SampleCache::writeWav(sound, wave.data(), wave.data(), 4800, 48000);
        Project s;
        s.tracks.clear();
        const int first = s.addTrack(TrackKind::Audio, InstrumentType::Sampler, QStringLiteral("Unrelated")).id;
        const int keys = s.addTrack(TrackKind::Instrument, InstrumentType::Sampler, QStringLiteral("Keys")).id;
        const int layer = s.addTrack(TrackKind::Instrument, InstrumentType::Synth, QStringLiteral("Pad")).id;
        const int room = s.addTrack(TrackKind::Bus, InstrumentType::Sampler, QStringLiteral("Room")).id;
        const int part = s.addTrack(TrackKind::Bus, InstrumentType::Sampler, QStringLiteral("Drums")).id;
        s.addNoteClip(keys, 0, TICKS_PER_BAR);
        s.track(part)->group = true;
        s.track(first)->output = part;
        s.track(keys)->samplePath = sound;
        s.track(keys)->sends = { { room, 0.4f } };
        s.track(keys)->muted = true;
        s.track(layer)->notesFrom = keys;
        s.track(room)->effects = { effect(s, EffectType::Reverb) };
        const size_t side = size_t(sidechainParam(EffectType::Compressor));
        s.track(layer)->effects = { effect(s, EffectType::Compressor) };
        s.track(layer)->effects[0].params[side] = float(s.trackNumber(keys));
        s.track(keys)->effects = { effect(s, EffectType::Compressor) };
        s.track(keys)->effects[0].params[side] = float(s.trackNumber(first));
        const int uid = s.track(layer)->effects[0].uid;
        modulation::addLfo(s, QStringLiteral("fx/%1/%2/0").arg(layer).arg(uid));
        modulation::addLfo(s, QStringLiteral("tr/%1/vol").arg(first));
        const QJsonObject untouched = s.toJson();
        check(trackfiles::save(s, keys, kept, &err) && trackfiles::exists(kept) && trackfiles::list().contains(kept) && s.toJson() == untouched, "keep a track for other songs");
        QFile::remove(sound);
        Project file, song;
        song.tracks.clear();
        song.addTrack(TrackKind::Instrument, InstrumentType::Synth, QStringLiteral("keys"));
        const int own = song.addTrack(TrackKind::Bus, InstrumentType::Sampler, QStringLiteral("room")).id;
        const size_t before = song.tracks.size();
        check(trackfiles::load(kept, file, &err) && file.tracks.size() == 3 && file.clips.empty() && file.lfos.size() == 1, "with its layers and its buses, and nothing else");
        const int added = trackfiles::add(song, file);
        const Track* t = song.track(added);
        const Track* pad = song.tracks.size() == before + 2 ? &song.tracks.back() : nullptr;
        check(t && pad && t->name == QStringLiteral("Keys 2") && !t->muted && QFile::exists(t->samplePath) && pad->notesFrom == added, "added to a song, with its sound and its layer");
        check(t && t->sends.size() == 1 && t->sends[0].target == own && t->sends[0].level == 0.4f, "sent to the bus the song already has");
        check(t && pad && int(pad->effects[0].params[side]) == song.trackNumber(added) && t->effects[0].params[side] == 0, "a sidechain finds its track, or none");
        check(pad && song.lfos.size() == 1 && resolveParam(song, song.lfos[0].param).valid() && song.lfos[0].param.startsWith(QStringLiteral("fx/%1/").arg(pad->id)), "its LFOs move the settings of the copy");
        Project empty;
        empty.tracks.clear();
        trackfiles::add(empty, file);
        trackfiles::add(empty, file);
        check(empty.tracks.size() == 5 && empty.track(empty.tracks[0].sends[0].target)->effects.size() == 1, "a bus that is not there comes with it, once");
        std::set<int> ids;
        bool alone = true;
        for (const Track& x : empty.tracks) { alone &= ids.insert(x.id).second; for (const auto& e : x.effects) alone &= ids.insert(e.uid).second; }
        check(alone, "every copy has its own ids");
        Project drums, twice;
        drums.tracks.clear();
        twice.tracks.clear();
        const int plugin = drums.addTrack(TrackKind::Instrument, InstrumentType::Vst3, QStringLiteral("Machine")).id;
        const int snare = drums.addTrack(TrackKind::Bus, InstrumentType::Sampler, QStringLiteral("Snare")).id;
        drums.track(snare)->outputOf = plugin;
        drums.track(snare)->outputPair = 1;
        Project machine;
        trackfiles::only(drums, plugin, machine);
        trackfiles::add(twice, machine);
        trackfiles::add(twice, machine);
        check(twice.tracks.size() == 4 && twice.tracks[1].outputOf == twice.tracks[0].id && twice.tracks[3].outputOf == twice.tracks[2].id, "the outputs of an instrument stay with it");
        Project group;
        trackfiles::only(s, part, group);
        check(group.tracks.size() == 2 && group.track(first)->output == part, "a group is kept with its tracks");
        QDir(trackfiles::folder() + QLatin1Char('/') + kept).removeRecursively();
    }

    // What players show, in the exported files: the sound does not change
    {
        Project song;
        song.title = QString::fromUtf8("Été à Tōkyō");
        song.bpm = 92.5;
        song.scaleRoot = 9;
        song.scale = ScaleType::Minor;
        song.lyrics = { { 1, 0, QStringLiteral("[Verse]") }, { 2, 0, QString::fromUtf8("Où es-tu ?") }, { 3, 96, QStringLiteral("Here") } };
        const SongTags t = tagsOf(song, QStringLiteral(" Halfstar "));
        check(t.artist == QStringLiteral("Halfstar") && t.key == QStringLiteral("Am") && t.lyrics == QString::fromUtf8("Où es-tu ?\nHere"), "tags of a song: key, lyrics without the names of the parts");
        std::vector<float> l(48000), r(48000);
        for (size_t i = 0; i < l.size(); ++i) { l[i] = 0.5f * std::sin(float(i) * 0.05f); r[i] = 0.4f * std::sin(float(i) * 0.031f); }
        const auto read = [](const QString& path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); };
        for (const char* type : { "wav", "flac", "mp3" }) {
            const QString file = root + QStringLiteral("/tags.") + QLatin1String(type);
            const auto* enc = Extensions::get().encoder(QLatin1String(type));
            if (qstrcmp(type, "wav") == 0) SampleCache::writeWav(file, l.data(), r.data(), int(l.size()), 48000);
            else if (!enc || !enc->encode(file, l.data(), r.data(), l.size(), 48000, qstrcmp(type, "mp3") ? 24 : 192, &err)) { check(qstrcmp(type, "mp3") == 0 && !enc, "encode a file to tag"); continue; }
            const SamplePtr before = SampleCache::decodeFile(file, 48000);
            const bool once = tags::write(file, t), twice = qstrcmp(type, "mp3") || tags::write(file, t);
            const SamplePtr after = SampleCache::decodeFile(file, 48000);
            const QByteArray all = read(file);
            QByteArray title = t.title.toUtf8();
            if (qstrcmp(type, "mp3") == 0) { title.clear(); for (const QChar c : t.title) { title.append(char(c.unicode() & 0xff)); title.append(char(c.unicode() >> 8)); } }
            check(once && twice && all.count(title) == 1 && before && after && before->left == after->left && before->right == after->right && before->left.size() >= l.size(), type);
        }
        const QString other = root + QStringLiteral("/other.wav");
        { QFile f(other); if (f.open(QIODevice::WriteOnly)) f.write("not a sound"); }
        check(!tags::write(other, t) && read(other) == "not a sound" && !tags::write(root + QStringLiteral("/nothing.flac"), t), "a file that is something else is left alone");
    }
    return failures;
}

} // namespace halfstar
