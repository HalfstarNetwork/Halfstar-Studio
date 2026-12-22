#include "ProjectFilesSelfTest.h"
#include "core/App.h"
#include "core/Extensions.h"
#include "core/ProjectFiles.h"
#include "core/ProjectStore.h"
#include "core/SongPicture.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <algorithm>
#include <cmath>
#include <cstdio>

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
    return failures;
}

} // namespace halfstar
