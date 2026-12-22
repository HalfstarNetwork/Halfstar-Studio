#include "BugSelfTest.h"
#include "MidiFile.h"
#include "audio/Sample.h"
#include "core/App.h"
#include "core/Groups.h"
#include "core/PluginManager.h"
#include "core/Presets.h"
#include "core/ProjectStore.h"
#include "net/Archive.h"
#include "quick/GuideController.h"
#include "quick/Studio.h"
#include "ui/TrackActions.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSettings>
#include <QTemporaryDir>
#include <algorithm>
#include <cmath>
#include <cstdio>
#ifdef Q_OS_LINUX
#include <csignal>
#include <sys/resource.h>
#endif

namespace halfstar {

namespace {

constexpr int RATE = 48000;
constexpr int BLOCK = 480;
constexpr int BAR = 96000;      // samples, at 120 BPM

struct Bench {
    App& app = App::get();
    AudioEngine& engine = app.engine();
    QTemporaryDir dir;
    int failures = 0;

    void check(bool ok, const char* what) {
        fprintf(stderr, "%s %s\n", ok ? "PASS" : "FAIL", what);
        failures += !ok;
    }
    QString sound(const QString& name, int frames, const std::function<float(int)>& at) const {
        std::vector<float> x(size_t(frames), 0.f);
        for (int i = 0; i < frames; ++i) x[size_t(i)] = at(i);
        const QString path = dir.filePath(name);
        QDir().mkpath(QFileInfo(path).absolutePath());
        SampleCache::writeWav(path, x.data(), x.data(), frames, RATE, 32);
        return path;
    }
    // An empty project at 120 BPM
    Project& fresh() {
        app.newProject(QString());
        Project& p = app.project();
        const auto g = p.lock();
        p.clear();
        p.master.effects.clear();
        p.master.volume = unity();
        return p;
    }
    static float unity() { return std::sqrt(1.f / 1.4125f); }
    // A track that holds a constant level as long as its notes last
    int held(Project& p, const QString& flat) const {
        Track& t = p.addTrack(TrackKind::Instrument, InstrumentType::Sampler, QStringLiteral("Held"));
        t.samplePath = flat;
        t.volume = unity();
        t.params[SamplerP::OneShot] = 0;
        t.params[SamplerP::Loop] = 1;
        t.params[SamplerP::Release] = 0.005f;
        return t.id;
    }
    std::vector<float> listen(int frames) {
        std::vector<float> out, buf(2 * BLOCK);
        while (int(out.size()) < frames) {
            engine.audioCallback(buf.data(), BLOCK);
            for (int i = 0; i < BLOCK; ++i) out.push_back(buf[size_t(i) * 2]);
        }
        return out;
    }
    void start() {
        app.notifyChanged(true);
        engine.prepareOffline(RATE);
        engine.setPosition(0);
        engine.play();
    }
    std::vector<float> play(int frames) {
        start();
        auto out = listen(frames);
        engine.stop();
        return out;
    }
};

float level(const std::vector<float>& x, size_t from, size_t to) {
    float m = 0;
    for (size_t i = from; i < to && i < x.size(); ++i) m = std::max(m, std::abs(x[i]));
    return m;
}
int lastAbove(const std::vector<float>& x, float limit) {
    for (size_t i = x.size(); i-- > 0;) if (std::abs(x[i]) > limit) return int(i);
    return -1;
}

void notes(Bench& b) {
    const QString flat = b.sound(QStringLiteral("flat.wav"), BAR, [](int) { return 0.25f; });
    {
        // A pattern made shorter than its notes (a row of the Sequencer with its own length)
        Project& p = b.fresh();
        const int track = b.held(p, flat);
        Clip& c = p.addNoteClip(track, 0, 4 * TICKS_PER_BAR, TICKS_PER_BAR);
        Note n;
        n.length = 3 * TICKS_PER_BAR;
        n.velocity = 1;
        p.pattern(c.patternId)->notes = { n };
        p.loopEnd = 4 * TICKS_PER_BAR;
        const auto x = b.play(9 * BAR);
        b.check(std::abs(level(x, BAR / 4, BAR / 2) - 0.25f) < 0.01f && std::abs(level(x, 5 * BAR / 4 + 3 * BAR, 9 * BAR / 2) - 0.25f) < 0.01f && std::abs(level(x, 33 * BAR / 4, 17 * BAR / 2) - 0.25f) < 0.01f,
                "a note longer than its pattern does not ring for ever when the song loops");
    }
    {
        // At 120 BPM the end of the loop falls between two blocks, at others inside one
        Project& p = b.fresh();
        const int track = b.held(p, flat);
        Clip& c = p.addNoteClip(track, 0, TICKS_PER_BAR);
        Note n;
        n.length = TICKS_PER_BAR;
        n.velocity = 1;
        p.pattern(c.patternId)->notes = { n };
        bool ok = true;
        for (const double bpm : { 120.0, 125.0, 90.0, 133.7 }) {
            p.bpm = bpm;
            const auto x = b.play(5 * BAR);
            for (int bar = 0; bar < 3; ++bar) {     // in the middle of each repeat
                const size_t at = size_t((bar + 0.5) * 240 / bpm * RATE);
                ok &= std::abs(level(x, at, at + 4800) - 0.25f) < 0.02f;
            }
        }
        b.check(ok, "a note as long as the loop is not heard twice");
    }
    {
        Project& p = b.fresh();
        const int track = b.held(p, flat);
        Clip& c = p.addNoteClip(track, 0, TICKS_PER_BAR);
        Note n;
        n.start = TICKS_PER_STEP;
        n.velocity = 1;
        p.pattern(c.patternId)->notes = { n };
        const int straight = lastAbove(b.play(BAR / 2), 1e-3f);
        p.pattern(p.clips[0].patternId)->swing = 1;
        const int swung = lastAbove(b.play(BAR / 2), 1e-3f);
        b.check(std::abs(swung - straight - int(0.66 * BAR / 16)) <= 1, "a note that swings ends on time, to the sample");
    }
    {
        // Launched without a grid, somewhere between two ticks
        Project& p = b.fresh();
        const int track = b.held(p, flat);
        Clip& c = p.addNoteClip(track, 0, TICKS_PER_BAR);
        Note n;
        n.length = PPQ;
        n.velocity = 1;
        p.pattern(c.patternId)->notes = { n };
        const int clip = c.id;
        const int other = p.addTrack(TrackKind::Instrument, InstrumentType::Sampler, QStringLiteral("Other")).id;
        const int empty = p.addNoteClip(other, 0, TICKS_PER_BAR).id;
        b.app.notifyChanged(true);
        b.engine.prepareOffline(RATE);
        bool ok = true;
        for (const int wait : { 480, 960, 1440, 4800 }) {
            b.engine.launch({ { other, empty } }, 0);
            b.listen(wait);
            b.engine.launch({ { track, clip } }, 0);
            ok &= level(b.listen(4800), 480, 4800) > 0.2f;
            b.engine.stop();
        }
        b.check(ok, "a clip launched at once plays its first note");
    }
}

void exports(Bench& b) {
    Project& p = b.fresh();
    const QString flat = b.sound(QStringLiteral("flat.wav"), BAR, [](int) { return 0.25f; }), loud = b.sound(QStringLiteral("loud.wav"), 4 * BAR, [](int) { return 0.9f; });
    Track& t = p.addTrack(TrackKind::Audio, InstrumentType::Sampler, QStringLiteral("Audio"));
    t.volume = Bench::unity();
    Clip c;
    c.id = p.newId();
    c.type = ClipType::Audio;
    c.track = t.id;
    c.audioPath = flat;
    c.tempoSync = false;
    p.clips.push_back(c);
    b.app.notifyChanged(true);
    b.engine.prepareOffline(RATE);
    b.engine.previewSample(loud);
    AudioEngine::ExportOptions opt;
    opt.wavPath = b.dir.filePath(QStringLiteral("out.wav"));
    QString error;
    // The space bar while the file is written
    const bool ok = b.engine.exportSong(opt, [&](double) { b.engine.togglePlay(); b.engine.setPosition(0); return true; }, &error);
    b.engine.stopPreview();
    const SamplePtr s = SampleCache::decodeFile(opt.wavPath, RATE);
    b.check(ok && s && level(s->left, 0, size_t(BAR)) < 0.26f, "a sound listened to in the Browser is not in the export");
    b.check(s && level(s->left, BAR * 3 / 4, BAR * 7 / 8) > 0.24f && s->frames() >= BAR, "playing or stopping during an export does not cut the file");
}

void soundCard(Bench& b) {
    Project& p = b.fresh();
    p.addNoteClip(p.addTrack(TrackKind::Instrument, InstrumentType::Sampler, QStringLiteral("A")).id, 0, TICKS_PER_BAR);
    b.app.notifyChanged(true);
    if (!b.engine.start()) return;      // a computer without sound
    b.engine.play();
    int lost = 0;
    const auto heard = QObject::connect(&b.engine, &AudioEngine::outputLost, [&](const QString& now) { lost += !now.isEmpty(); });
    b.engine.outputStopped();
    QElapsedTimer t;
    for (t.start(); !lost && t.elapsed() < 5000;) QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    b.check(lost == 1 && b.engine.isRunning() && b.engine.isPlaying(), "a sound card that is unplugged is replaced by another one, and the song goes on");
    for (t.start(); t.elapsed() < 300;) QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    b.engine.stop();
    b.engine.shutdown();
    for (t.start(); t.elapsed() < 300;) QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    b.check(lost == 1 && !b.engine.isRunning(), "one that is closed on purpose is not taken for one that is gone");
    QObject::disconnect(heard);
}

void plugins(Bench& b) {
    // One of ours stands for a plugin from elsewhere
    const QString path = PluginManager::instance().nativeBundle(QStringLiteral("effect:Utility"));
    if (path.isEmpty()) return;
    Project& p = b.fresh();
    int track;
    {
        const auto g = p.lock();
        Track& t = p.addTrack(TrackKind::Audio, InstrumentType::Sampler, QStringLiteral("Audio"));
        track = t.id;
        EffectSlot e;
        e.uid = p.newId();
        e.type = EffectType::Vst3;
        e.pluginPath = path;
        t.effects.push_back(e);
        ++p.structureVersion;
    }
    b.app.notifyChanged(true);
    b.engine.prepareOffline(RATE);
    b.app.commit(QStringLiteral("Add"));
    const auto plugin = [&](int id) -> PluginInstance* { return p.track(id) && !p.track(id)->effects.empty() ? b.engine.effectPlugin(p.track(id)->effects[0].uid) : nullptr; };
    PluginInstance* own = plugin(track);
    if (!own) { b.check(false, "the plugin loads"); return; }
    // A knob is turned in its window
    const auto params = own->parameters();
    const unsigned knob = params.front().id;
    const auto value = [&](int id) { auto* i = plugin(id); if (!i) return -1.f; b.listen(BLOCK); i->takeFeedback(); return i->parameterValue(params.front()); };
    own->editLikeWindow(knob, 0.9);
    const float turned = value(track);
    b.check(std::abs(turned - params.front().value) > 0.01f, "(a knob of the plugin was turned)");
    const int copy = duplicateTrack(track);
    b.check(std::abs(value(copy) - turned) < 1e-3f, "the copy of a track has the plugins as they are, not as they were at the last save");
    { const auto g = p.lock(); p.removeTrack(track); }
    b.app.notifyChanged(true);
    b.app.commit(QStringLiteral("Delete track"));
    b.app.undo();
    b.check(std::abs(value(track) - turned) < 1e-3f, "a plugin that was deleted comes back as it was with an undo");
}

void projects(Bench& b) {
    // Deleting a group inside another one
    {
        Project p;
        const int a = p.addTrack(TrackKind::Instrument, InstrumentType::Sampler, QStringLiteral("A")).id;
        const int inner = groups::create(p, { a }, QStringLiteral("Inner")), outer = groups::create(p, { inner }, QStringLiteral("Outer"));
        p.removeTrack(inner);
        b.check(p.track(a)->output == outer, "the tracks of a group that is deleted stay in the group around it");
    }
    // Values that no editor makes
    {
        Project p;
        const int track = p.addTrack(TrackKind::Instrument, InstrumentType::Sampler, QStringLiteral("A")).id;
        const Clip& c = p.addNoteClip(track, 0, TICKS_PER_BAR);
        p.pattern(c.patternId)->notes = { Note() };
        QJsonObject o = p.toJson();
        QJsonArray patterns = o["patterns"].toArray(), tracks = o["tracks"].toArray(), clips = o["clips"].toArray();
        QJsonObject pattern = patterns[0].toObject(), first = tracks[0].toObject(), clip = clips[0].toObject();
        QJsonArray notes;       // (compilers do not agree on what an array of one array is)
        notes.append(QJsonArray { 0, 2147483647, 4000, 50, 2000000000, 0 });
        notes.append(QJsonArray { 24 });
        notes.append(QStringLiteral("note"));
        pattern["notes"] = notes;
        patterns[0] = pattern;
        first["volume"] = 1000;
        tracks[0] = first;
        clip["length"] = 2147483647;
        clips[0] = clip;
        o["patterns"] = patterns;
        o["tracks"] = tracks;
        o["clips"] = clips;
        QJsonArray broken;
        broken.append(QJsonArray());
        broken.append(1);
        o["markers"] = broken;
        o["midi"] = broken;
        QJsonObject macro;
        macro["targets"] = broken;
        QJsonArray macros;
        macros.append(macro);
        o["macros"] = macros;
        Project back;
        const bool read = back.fromJson(o);
        const Note n = back.patterns[0].notes[0];
        b.check(read && n.roll <= 32 && n.key <= 127 && n.velocity <= 1 && back.tracks[0].volume <= 1 && back.songLengthTicks() > 0, "a damaged project is read within reason");
    }
    b.check(ProjectStore::sanitize(QStringLiteral("Intro... ")) == QStringLiteral("Intro") && ProjectStore::sanitize(QStringLiteral("Aux")) == QStringLiteral("_Aux")
            && ProjectStore::sanitize(QStringLiteral("a/b\n")) == QStringLiteral("a_b") && ProjectStore::sanitize(QStringLiteral("...")) == QStringLiteral("Untitled") && ProjectStore::sanitize(QStringLiteral("Auxerre")) == QStringLiteral("Auxerre"),
            "names that Windows refuses are changed");
    // Two projects lying in one folder, among other files
    {
        const QString kick = b.sound(QStringLiteral("Desk/kick.wav"), 1000, [](int) { return 0.1f; });
        b.sound(QStringLiteral("Desk/film.wav"), 1000, [](int) { return 0.2f; });
        const QString one = b.dir.filePath(QStringLiteral("Desk/One.hstudio")), two = b.dir.filePath(QStringLiteral("Desk/Two.hstudio"));
        QString error, now;
        Project p;
        p.addTrack(TrackKind::Instrument, InstrumentType::Sampler, QStringLiteral("Kick")).samplePath = kick;
        p.title = QStringLiteral("One");
        p.save(one);
        Project q;
        q.title = QStringLiteral("Two");
        q.save(two);
        Project left;
        b.check(!ProjectStore::renameProject(one, QStringLiteral("Two"), &now, &error) && !error.isEmpty() && QFileInfo::exists(one) && left.load(two) && left.tracks.empty(), "a project is not renamed over another one");
        const QString copy = ProjectStore::duplicateProject(one, &error);
        const QString folder = QFileInfo(copy).absolutePath();
        Project made;
        b.check(!copy.isEmpty() && made.load(copy) && made.tracks.size() == 1 && made.tracks[0].samplePath.startsWith(folder) && QFileInfo::exists(made.tracks[0].samplePath), "a project lying among other files is duplicated with its sounds");
        b.check(!QFileInfo::exists(folder + QStringLiteral("/film.wav")) && !QFileInfo::exists(folder + QStringLiteral("/Two.hstudio")), "and without the files around it");
        if (!copy.isEmpty()) QDir(folder).removeRecursively();
        ProjectStore::removeRecent(copy);
    }
}

// The guided tour goes on when things are really done, and only then
void tour(Bench& b) {
    const QVariant before = QSettings().value(QStringLiteral("ui/tourDone"));
    Studio studio;
    GuideController guide(&studio);
    const auto wait = [&](int step) { QElapsedTimer clock; clock.start(); while (guide.step() != step && clock.elapsed() < 4000) QCoreApplication::processEvents(QEventLoop::AllEvents, 20); return guide.step() == step; };
    Project& p = b.fresh();
    int asked = 0;
    QObject::connect(&studio, &Studio::newProjectRequested, &studio, [&] { ++asked; });
    guide.start();
    b.check(guide.step() == GuideController::Offer && asked == 1 && !guide.ready(), "the tour asks for a template when there is nothing to play with");
    b.app.newProject(QStringLiteral("halfstar.trap"));
    b.check(guide.step() == GuideController::Listen && guide.target() == QStringLiteral("play"), "and begins with it");
    studio.togglePlay();
    b.check(guide.succeeded() && wait(GuideController::Beat), "it goes on when the song plays");
    studio.stop();
    const auto note = [&] { { auto g = p.lock(); Note n; n.key = 61 + int(p.patterns.front().notes.size()) % 12; n.start = 7; p.patterns.front().notes.push_back(n); } b.app.commit(QStringLiteral("Note")); };
    studio.setCurrentPanel(QStringLiteral("Piano roll"));
    note();
    studio.setCurrentPanel(QStringLiteral("Sequencer"));
    { auto g = p.lock(); p.tracks.front().pan = 0.3f; }
    b.app.commit(QStringLiteral("Pan"));
    b.check(!guide.succeeded(), "what is done elsewhere, or is something else, does not count");
    note();
    b.check(guide.succeeded() && wait(GuideController::Melody), "a step that is added in the Sequencer does");
    QString opened;
    QObject::connect(&studio, &Studio::panelRequested, &studio, [&](const QString& name) { opened = name; });
    guide.showMe();
    b.check(opened == QStringLiteral("pianoroll") && !guide.succeeded(), "it shows where, and lets the user do it");
    studio.setCurrentPanel(QStringLiteral("Piano roll"));
    note();
    b.check(guide.succeeded() && wait(GuideController::Longer), "then a note");
    { auto g = p.lock(); p.duplicateClip(p.clips.front().id, 64 * TICKS_PER_BAR); }
    b.app.commit(QStringLiteral("Duplicate"));
    b.check(guide.succeeded() && wait(GuideController::Mix), "then a longer song");
    { auto g = p.lock(); p.tracks.front().volume *= 0.5f; }
    b.app.commit(QStringLiteral("Volume"));
    b.check(guide.succeeded() && wait(GuideController::Export), "then a fader");
    guide.showMe();
    b.check(guide.succeeded() && wait(GuideController::End) && QSettings().value(QStringLiteral("ui/tourDone")).toBool(), "it ends with the export, and does not come back by itself");
    guide.next();
    b.check(guide.step() == GuideController::Off, "and goes away");
    if (before.isValid()) QSettings().setValue(QStringLiteral("ui/tourDone"), before);
    else QSettings().remove(QStringLiteral("ui/tourDone"));
}

// A disk without any room left: Linux can say so for files past a size
void fullDisk(Bench& b) {
#ifdef Q_OS_LINUX
    QTemporaryDir dir;
    const auto file = [&](const char* name) { return dir.filePath(QString::fromLatin1(name)); };
    const auto contents = [](const QString& path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); };
    const QString kind = QStringLiteral("Selftest"), preset = presets::folder(kind) + QStringLiteral("/Full.hspreset");
    QString error;
    std::vector<midi::Track> tracks(1);
    for (int i = 0; i < 200; ++i) { Note n; n.start = i * 24; n.length = 12; tracks[0].notes.push_back(n); }
    QDir().mkpath(file("in"));
    const std::vector<float> sound(4800, 0.1f);
    bool ready = presets::save(kind, QStringLiteral("Full"), { 0.25f }, &error) && midi::write(file("song.mid"), tracks, {}, &error);
    ready &= SampleCache::writeWav(file("in/sound.wav"), sound.data(), sound.data(), int(sound.size()), 48000, 16) && archive::create(file("in"), QString(), file("pack.zip"), &error);
    Project project;
    ready &= project.save(file("song.hstudio"), &error);
    const QByteArray before = contents(preset), saved = contents(file("song.hstudio")), song = contents(file("song.mid"));

    rlimit limit {};
    getrlimit(RLIMIT_FSIZE, &limit);
    const rlimit none { 64, limit.rlim_max };
    const auto was = std::signal(SIGXFSZ, SIG_IGN);
    setrlimit(RLIMIT_FSIZE, &none);     // from here to the end of it, nothing is written on the screen: it may be a file
    QString told[5];
    const bool wrote[5] = { presets::save(kind, QStringLiteral("Full"), std::vector<float>(100, 0.5f), &told[0]), midi::write(file("song.mid"), tracks, {}, &told[1]),
                            SampleCache::writeWav(file("new.wav"), sound.data(), sound.data(), int(sound.size()), 48000, 16, &told[2]), archive::extract(file("pack.zip"), file("out"), 1 << 24, &told[3]), project.save(file("song.hstudio"), &told[4]) };
    setrlimit(RLIMIT_FSIZE, &limit);
    std::signal(SIGXFSZ, was);
    b.check(ready && !wrote[0] && !told[0].isEmpty() && contents(preset) == before, "a full disk: a preset that cannot be saved leaves the one it had to replace");
    b.check(!wrote[1] && !told[1].isEmpty() && contents(file("song.mid")) == song, "the same for a MIDI file");
    b.check(!wrote[2] && !told[2].isEmpty() && !QFile::exists(file("new.wav")), "half a sound is not left behind");
    b.check(!wrote[3] && !told[3].isEmpty() && !told[3].contains(QStringLiteral("damaged")), "an archive is not said to be damaged");
    b.check(!wrote[4] && !told[4].isEmpty() && contents(file("song.hstudio")) == saved && !saved.isEmpty(), "and a small project is never replaced by the beginning of itself");
    QFile::remove(preset);
#else
    Q_UNUSED(b)
#endif
}

} // namespace

int runBugSelfTest() {
    Bench b;
    notes(b);
    exports(b);
    soundCard(b);
    plugins(b);
    projects(b);
    tour(b);
    fullDisk(b);
    b.app.newProject(QString());
    b.engine.shutdown();
    fprintf(stderr, b.failures ? "SELFTEST FAILED\n" : "SELFTEST OK\n");
    return b.failures;
}

} // namespace halfstar
