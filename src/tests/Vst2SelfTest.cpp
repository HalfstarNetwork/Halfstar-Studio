// VST2 plugins: found, described, heard, automated and saved. With the path of plugins: tries those
#include "Vst2SelfTest.h"
#include "core/App.h"
#include "core/Bounce.h"
#include "core/Freeze.h"
#include "core/PluginOutputs.h"
#include "core/Project.h"
#include "vst/EditorWindow.h"
#include "ui/TrackActions.h"
#include "vst/PluginGuard.h"
#include "vst/PluginScanner.h"
#include "vst/Vst2Host.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QSettings>
#include <QThread>
#include <QTemporaryDir>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <thread>

namespace halfstar {

static float peak(const std::vector<float>& x) { float p = 0; for (const float v : x) p = std::max(p, std::abs(v)); return p; }

// Any plugin: it has to be heard, to keep its settings, and to give finite numbers
static bool tryOne(const QString& file) {
    QString error;
    const auto found = vst2::describe(file, &error);
    if (found.isEmpty()) { fprintf(stderr, "FAIL %s: %s\n", qPrintable(file), qPrintable(error)); return false; }
    bool good = true;
    for (const auto& d : found) {
        const auto p = PluginHost::load(d.path, d.instrument, 48000, 512, &error);
        if (!p) { fprintf(stderr, "FAIL %s: %s\n", qPrintable(d.name), qPrintable(error)); good = false; continue; }
        const auto params = p->parameters();
        TransportInfo t;
        t.playing = true;
        std::vector<float> l(512), r(512);
        float loudest = 0, after = 0;
        bool finite = true;
        for (int b = 0; b < 400; ++b) {
            for (size_t i = 0; i < 512; ++i) l[i] = r[i] = d.instrument ? 0.f : 0.3f * float(std::sin(double(size_t(b) * 512 + i) * 0.05));
            std::vector<NoteEvent> notes;
            if (d.instrument && b == 2) notes.push_back({ 0, true, 60, 0.8f, false, 1 });
            if (d.instrument && b == 90) notes.push_back({ 0, false, 60, 0.f, false, 1 });
            p->process(l.data(), r.data(), 512, notes, t);
            for (const float v : l) finite &= std::isfinite(v);
            loudest = std::max(loudest, peak(l));
            if (b > 380) after = std::max(after, peak(l));
            t.ppqPosition += 512 / 48000.0 * t.bpm / 60;
        }
        bool kept = true;
        if (!params.empty()) {
            const auto& first = params.front();
            p->setParameter(int(first.id), 0.25);
            p->process(l.data(), r.data(), 512, {}, t);
                        if (const auto sounds = p->programs(); !sounds.isEmpty()) {
                p->setProgram(1);
                p->process(l.data(), r.data(), 512, {}, t);
                fprintf(stderr, "     %d sounds, the second: %s\n", int(sounds.size()), qPrintable(p->programs().value(p->program())));
                kept = p->program() == 1;
            }
            const float set = p->parameterValue(first);
            const QByteArray state = p->saveState();
            const auto again = PluginHost::load(d.path, d.instrument, 48000, 512, &error);
            if (again) again->loadState(state);
            kept &= again && std::abs(again->parameterValue(first) - set) < 0.02f;
        }
        const bool ok = finite && loudest > 1e-4f && kept && (!d.instrument || after < loudest);
        good &= ok;
        fprintf(stderr, "%s %s (%s, %s): %d settings, latency %d, peak %.3f, then %.4f%s%s\n", ok ? "PASS" : "FAIL", qPrintable(d.name), qPrintable(d.vendor), d.instrument ? "instrument" : "effect",
                int(params.size()), p->latency(), double(loudest), double(after), finite ? "" : ", not finite", kept ? "" : ", settings lost");
    }
    return good;
}

int runVst2SelfTest(const QStringList& others) {
    int failures = 0;
    const auto check = [&](bool ok, const char* what) { fprintf(stderr, "%s %s\n", ok ? "PASS" : "FAIL", what); failures += !ok; };
    if (!others.isEmpty()) {
        for (const QString& f : others) failures += !tryOne(f);
        return failures;
    }
    // Made with the application, in the folder of the build
    QString file;
    for (QDir d(QCoreApplication::applicationDirPath()); file.isEmpty(); ) {
        for (const auto& f : QDir(d.filePath(QStringLiteral("tests"))).entryInfoList({ QStringLiteral("HsTestVst2.*") }, QDir::Files)) if (vst2::isPlugin(f.filePath())) file = f.absoluteFilePath();
        if (!d.cdUp()) break;
    }
    if (file.isEmpty()) { fprintf(stderr, "The test plugins were not built: nothing to test\n"); return 0; }

    QString error;
    const auto found = vst2::describe(file, &error);
    check(found.size() == 2 && found[0].name == QStringLiteral("Test Gain") && !found[0].instrument && found[1].name == QStringLiteral("Test Tone") && found[1].instrument && found[1].path.endsWith(QStringLiteral("#2")) && found[1].format == QStringLiteral("VST2"), "the plugins of a shell are found, with what they are");
    if (found.size() != 2) return failures;
    TransportInfo t;
    t.bpm = 93;
    t.playing = true;

    // An effect
    {
        const auto p = PluginHost::load(found[0].path, false, 48000, 512, &error);
        check(p && p->name() == QStringLiteral("Test Gain") && !p->isInstrument() && p->latency() == 32 && !p->hasEditor(), "an effect is loaded");
        if (!p) return failures + 1;
        std::vector<float> l(3000, 0.8f), r(3000, -0.4f);
        p->process(l.data(), r.data(), 3000, {}, t);
        check(std::abs(l[0] - 0.4f) < 1e-6f && std::abs(l[2999] - 0.4f) < 1e-6f && std::abs(r[2999] + 0.2f) < 1e-6f, "blocks longer than its own are cut and put together");
        const auto params = p->parameters();
        check(params.size() == 2 && params[0].name == QStringLiteral("Gain") && params[0].unit == QStringLiteral("%") && std::abs(params[0].value - 0.5f) < 1e-6f && std::abs(params[0].def - 0.5f) < 1e-6f, "its settings, with their names and values");
        check(p->parameterText(0, 0.5) == QStringLiteral("half %") && p->parameterText(0, 0.9).isEmpty() && p->parameterText(99, 0.5).isEmpty(), "their value in words, when it is the one they have");
        p->setParameter(0, 1.0);
        std::fill(l.begin(), l.end(), 0.8f);
        p->process(l.data(), r.data(), 64, {}, t);
        check(std::abs(l[0] - 0.8f) < 1e-6f && p->takeFeedback().edits.empty(), "a setting is changed, and what the plugin says about it is not taken for the user");
        p->editLikeWindow(0, 0.3);
        const auto told = p->takeFeedback();
        check(told.edits.size() == 1 && told.edits[0].id == 0 && std::abs(told.edits[0].value - 0.3) < 1e-6 && told.edits[0].done, "a knob turned in its window is told");
        check(p->programs() == QStringList { QStringLiteral("Soft"), QStringLiteral("Loud"), QStringLiteral("Program 3") } && p->program() == 0, "the sounds it came with, named or not");
        p->setProgram(1);
        p->setProgram(3);
        p->setProgram(-1);
        check(p->program() == 1 && std::abs(p->parameterValue(params[0]) - 0.5f) < 1e-6f && p->takeFeedback().valuesChanged, "one is chosen, and its settings are read again");
        p->editLikeWindow(0, 0.3);
        const QByteArray state = p->saveState();
        const auto other = PluginHost::load(found[0].path, false, 48000, 512, &error);
        other->loadState(state);
        check(std::abs(other->parameterValue(params[0]) - 0.3f) < 1e-6f && other->program() == 1, "its settings are saved, without a block of data of its own");
        other->loadState(QByteArray("rubbish"));
        other->loadState(state.left(state.size() - 3));
        other->loadState({});
        check(std::abs(other->parameterValue(params[0]) - 0.3f) < 1e-6f, "damaged settings change nothing");
        const auto tone = PluginHost::load(found[1].path, true, 48000, 512, &error);
        tone->loadState(state);
        check(tone && std::abs(tone->parameterValue(params[0]) - 0.5f) < 1e-6f, "nor do those of another plugin");
    }
    // An instrument
    {
        const auto p = PluginHost::load(found[1].path, true, 48000, 512, &error);
        std::vector<float> l(512, 0.7f), r(512, 0.7f);
        const auto play = [&](const std::vector<NoteEvent>& e) { std::fill(l.begin(), l.end(), 0.7f); p->process(l.data(), r.data(), 512, e, t); };
        play({ { 100, true, 69, 1.f, false, 1 } });
        check(l[99] == 0.f && l[100] == 0.5f && peak(l) == 0.5f, "a note begins on its sample, and only the main outputs are heard");
        play({ { 50, true, 69, 1.f, false, 2 } });
        play({ { 10, false, 69, 0.f, false, 1 } });
        check(l[400] != 0.f, "the first of two notes on a key ends, the second goes on");
        play({ { 10, false, 69, 0.f, false, 2 } });
        check(l[9] != 0.f && l[10] == 0.f, "until its own end");
        play({ { 0, true, 60, 1.f, false, 3 }, { 0, true, 64, 1.f, false, 4 } });
        p->allNotesOff();
        play({});
        check(peak(l) == 0.f, "all the notes are stopped");
        check(p->outputs() == QStringList { QStringLiteral("Ring") }, "the names of its other outputs");
        check(p->controllerParameter(129) >= 0 && p->controllerParameter(1) >= 0 && p->controllerParameter(128) >= 0 && p->controllerParameter(7) < 0, "the wheels of a keyboard, and its pressure");
        p->setParameter(p->controllerParameter(129), 1.0);
        play({});
        p->setParameter(0, 0.9);
        play({});
        const QByteArray state = p->saveState();
        const auto other = PluginHost::load(found[1].path, true, 44100, 512, &error);
        other->loadState(state);
        check(std::abs(other->parameterValue(other->parameters()[0]) - 0.9f) < 1e-6f, "its own data are saved, and the settings that it does not take back from them");
        // Its settings are saved while it plays
        std::atomic<bool> run { true };
        std::thread audio([&] { std::vector<float> a(256), b(256); int i = 0; while (run) { p->process(a.data(), b.data(), 256, { { 0, i % 2 == 0, 50, 1.f, false, 9 } }, t); ++i; } });
        for (int i = 0; i < 2000; ++i) { p->loadState(p->saveState()); p->setParameter(1, (i % 100) / 100.0); if (i % 50 == 0) p->reset(); p->takeFeedback(); }
        run = false;
        audio.join();
        p->allNotesOff();
        play({});
        check(peak(l) == 0.f, "saving, loading and playing at once: no note is left ringing");
    }
    // Its editor: in a place that is given to it, then in a window of its own
    {
        const auto p = PluginHost::load(found[1].path, true, 48000, 512, &error);
        QWidget place;
        EditorWindow* e = p->editorWindow();
        check(e && e->openIn(&place) && e->isInside() && e->size() == QSize(520, 300) && e->pos() == QPoint(0, 0), "its editor opens inside another window, with its size");
        check(e->open() && e->isOpen() && !e->isInside() && !e->parentWidget(), "then in its own window");
        check(e->openIn(&place) && e->isInside(), "and back");
        e->closeEditor();
        e->setParent(nullptr);
        check(!e->isOpen(), "it closes");
        const auto other = PluginHost::load(found[1].path, true, 48000, 512, &error);
        other->editorWindow()->openIn(&place);      // and goes with its plugin
    }

    // Files that are not plugins, and those that are gone
    {
        QTemporaryDir folder(QDir::tempPath() + QStringLiteral("/Plugins #1 XXXXXX"));
        const QString fake = folder.filePath(QStringLiteral("fake") + file.mid(file.lastIndexOf(QLatin1Char('.'))));
        { QFile f(fake); if (f.open(QIODevice::WriteOnly)) f.write(QByteArray(5000, 'x') + "VSTPluginMain"); }
        check(!PluginHost::load(fake, false, 48000, 512, &error) && !error.isEmpty() && !PluginHost::load(folder.filePath(QStringLiteral("gone")) + fake.mid(fake.lastIndexOf(QLatin1Char('.'))), false, 48000, 512, &error) && error.contains(QStringLiteral("not there")), "what cannot be loaded says why");
        // The list: made in another process, remembered, and nothing stops the application
        QSettings s;
        const QVariant folders = s.value("vst3/folders"), known = s.value("plugins/known");
        const QString copy = folder.filePath(QFileInfo(file).fileName());
        QFile::copy(file, copy);
        s.setValue("vst3/folders", QStringList { folder.path() });
        auto& scanner = PluginScanner::instance();
        const auto here = [&] { int n = 0; for (const auto& d : scanner.list()) n += d.path.startsWith(folder.path()); return n; };
        const auto problem = [&] { for (const auto& p : scanner.problems()) if (p.file == copy) return p.why; return QString(); };
        // Meanwhile the application lives: the longest time without its events being seen
        qint64 longest = 0;
        const auto scan = [&](bool again, const char* mood) {
            if (mood) qputenv("HALFSTAR_TEST_MOOD", mood);
            else qunsetenv("HALFSTAR_TEST_MOOD");
            scanner.refresh(again);
            QElapsedTimer all, turn;
            all.start();
            while (scanner.running() && all.elapsed() < 60000) { turn.start(); QCoreApplication::processEvents(QEventLoop::AllEvents, 5); longest = std::max(longest, turn.elapsed()); QThread::msleep(2); }
            qunsetenv("HALFSTAR_TEST_MOOD");
            return all.elapsed();
        };
        scanner.setTimeout(20000);
        const auto took = scan(false, nullptr);
        const int found2 = here();
        const auto after = scan(false, nullptr);
        fprintf(stderr, "     looked at in %lld ms, then %lld ms; never more than %lld ms without an answer\n", (long long)took, (long long)after, (long long)longest);
        check(found2 == 2 && here() == 2 && problem().isEmpty(), "plugins of a folder that was added are listed, others are left out");
        QFile(copy).setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        const auto touch = [&](int days) { QFile f(copy); return f.open(QIODevice::ReadWrite) && f.setFileTime(QDateTime::currentDateTime().addDays(-days), QFileDevice::FileModificationTime); };
        check(touch(3), "its file is another one");
        scan(false, "crash");
        check(here() == 0 && problem().contains(QStringLiteral("stopped")), "one that crashes is left out, and the application goes on");
        scan(false, nullptr);
        check(here() == 0, "it is not tried again by itself");
        scan(true, nullptr);
        check(here() == 2 && problem().isEmpty(), "but when it is asked for");
        check(touch(5), "its file is another one");
        scanner.setTimeout(2500);
        longest = 0;
        scan(false, "wait");
        fprintf(stderr, "     never more than %lld ms without an answer\n", (long long)longest);
        check(here() == 0 && problem().contains(QStringLiteral("too long")), "one that waits for ever is given up");
        check(longest < 400, "and nobody had to wait for it");
        // At the end: a plugin that was loaded stays in memory, and Windows does not let its file change any more
        check(PluginHost::load(copy + QStringLiteral("#2"), true, 48000, 512, &error) != nullptr, "a folder can have a # in its name");
        scanner.setTimeout(60000);
        if (folders.isValid()) s.setValue("vst3/folders", folders); else s.remove("vst3/folders");
        if (known.isValid()) s.setValue("plugins/known", known); else s.remove("plugins/known");
    }
    // The editor of a VST3 plugin takes the room there is, with its proportions
    if (const QString other = QFileInfo(file).dir().filePath(QStringLiteral("HsTestVst3.vst3")); QFileInfo::exists(other)) {
        for (const bool zoom : { false, true }) {
            qputenv("HALFSTAR_TEST_ZOOM", zoom ? "1" : "0");
            const auto p = PluginHost::load(other, true, 48000, 512, &error);
            QWidget place;
            EditorWindow* e = p ? p->editorWindow() : nullptr;
            const bool in = e && e->openIn(&place);
            const qreal k = in ? e->devicePixelRatioF() : 1;
            const auto size = [&](int w, int h) { e->fill(QSize(int(w / k), int(h / k))); return QSize(int(std::lround(e->width() * k)), int(std::lround(e->height() * k))); };
            const auto about = [](QSize a, int w, int h) { return std::abs(a.width() - w) <= 2 && std::abs(a.height() - h) <= 2; };
            check(in && about(size(1000, 500), 800, 500), zoom ? "VST3: an editor that can be zoomed fills the height" : "VST3: an editor that can be resized fills the height");
            check(in && about(size(800, 900), 800, 500), "VST3: or the width, and is never stretched");
            check(in && about(size(300, 190), 300, 187), "VST3: and is made smaller in a small window");
            if (e) { e->closeEditor(); e->setParent(nullptr); }
        }
        qunsetenv("HALFSTAR_TEST_ZOOM");
    }
    // The same outputs in a VST3 plugin, which has to be told which of them are used
    if (const QString other = QFileInfo(file).dir().filePath(QStringLiteral("HsTestVst3.vst3")); QFileInfo::exists(other)) {
        const auto p = PluginHost::load(other, true, 48000, 512, &error);
        check(p && p->outputs() == QStringList { QStringLiteral("Ring") }, "VST3: the names of the other outputs");
        if (p) {
            std::vector<float> l(256), r(256), ringL, ringR;
            const auto play = [&](bool on, int pair) {
                ringL.assign(256, 0.5f); ringR.assign(256, 0.f);
                const PluginInstance::Listener to { pair, ringL.data(), ringR.data() };
                p->hearOutputs(&to, 1);
                p->process(l.data(), r.data(), 256, on ? std::vector<NoteEvent> { { 0, true, 60, 1.f, false, 1 } } : std::vector<NoteEvent>(), t);
                p->hearOutputs(nullptr, 0);
            };
            play(true, 1);
            check(l[255] == 0.5f && ringL[255] == 0.5f, "VST3: an output that is not used is not heard");
            p->useOutputs({ 1 });
            play(true, 1);
            check(l[255] == 0.5f && ringL[0] == 0.75f && ringL[255] == 0.75f && ringR[255] == -0.125f, "VST3: one that is used is added to its track");
            play(false, 9);
            check(ringL[255] == 0.5f, "VST3: nor one that does not exist");
            p->useOutputs({});
            play(true, 1);
            check(l[255] == 0.5f && ringL[255] == 0.5f, "VST3: and it can be turned off");
            // The file is opened again, and closed, while this one plays
            PluginHost::describe(other);
            { const auto twin = PluginHost::load(other, true, 48000, 512, &error); }
            play(true, 1);
            check(l[255] == 0.5f, "VST3: a plugin goes on playing when another copy goes away");
            std::vector<NoteEvent> heard;
            p->hearNotes(&heard);
            p->process(l.data(), r.data(), 256, { { 9, true, 60, 0.5f, false, 7 }, { 200, false, 60, 0.f, false, 7 } }, t);
            p->hearNotes(nullptr);
            play(true, 1);
            check(heard.size() == 2 && heard[0].on && heard[0].key == 67 && heard[0].offset == 9 && heard[0].velocity == 0.5f && !heard[1].on && heard[1].offset == 200, "VST3: the notes that it plays itself are heard");
        }
    }
    // In a project
    {
        auto& a = App::get();
        a.engine().prepareOffline();
        a.newProject(QStringLiteral("halfstar.basic"));
        Project& p = a.project();
        int track;
        {
            auto g = p.lock();
            p.clips.clear();
            Track& tr = p.addTrack(TrackKind::Instrument, InstrumentType::Vst3, QStringLiteral("Tone"));
            tr.pluginPath = found[1].path;
            tr.pluginName = found[1].name;
            track = tr.id;
            Note n;
            n.key = 69;
            n.length = PPQ;
            p.pattern(p.addNoteClip(track, 0, TICKS_PER_BAR).patternId)->notes.push_back(n);
        }
        a.notifyChanged(true);
        const auto render = [&] { a.engine().setPosition(0); a.engine().play(); std::vector<float> out(2 * 9600); for (size_t i = 0; i < 9600; i += 480) a.engine().audioCallback(out.data() + 2 * i, 480); a.engine().stop(); return peak(out); };
        const float heard = render();
        a.engine().storePluginStates();
        Project back;
        check(heard > 0.05f && back.fromJson(p.toJson()) && back.track(track) && back.track(track)->pluginPath == found[1].path && !back.track(track)->pluginState.isEmpty(), "a VST2 instrument on a track is heard, and saved with the project");
        // The notes that it plays itself, an arpeggio, written in a clip
        {
            const int clip = [&] { auto g = p.lock(); return std::find_if(p.clips.begin(), p.clips.end(), [&](const Clip& c) { return c.track == track; })->id; }();
            QString why;
            const auto steps = [&](int made, int keys) {
                const Clip* c = p.clip(made);
                const Pattern* pat = c ? p.pattern(c->patternId) : nullptr;
                if (!pat || int(pat->notes.size()) != keys) { fprintf(stderr, "     %d notes %s\n", pat ? int(pat->notes.size()) : -1, qPrintable(why)); return false; }
                for (int i = 0; i < keys; ++i) if (const Note& n = pat->notes[size_t(i)]; n.start != i * TICKS_PER_STEP || n.length != TICKS_PER_STEP / 2 || n.key != 81 || std::abs(n.velocity - 100 / 127.f) > 1e-3f) { fprintf(stderr, "     %d: %d %d %d\n", i, n.start, n.length, n.key); return false; }
                return true;
            };
            const int made = bounce::notes(track, clip, nullptr, &why);
            check(steps(made, 4) && p.clip(clip)->muted && !p.track(track)->muted && p.trackIndex(p.clip(made)->track) == p.trackIndex(track) + 1, "the notes that a plugin plays are written in a clip, on their place");
            { auto g = p.lock(); p.clip(clip)->muted = false; p.removeTrack(p.clip(made)->track); }
            a.notifyChanged(true);
            const int all = bounce::notes(track, 0, nullptr, &why);
            check(steps(all, 4) && p.track(track)->muted, "those of the whole song too");
            { auto g = p.lock(); p.removeTrack(p.clip(all)->track); p.track(track)->muted = false; for (Note& n : p.pattern(p.clip(clip)->patternId)->notes) n.velocity = 0.5f; p.clip(clip)->muted = true; }
            a.notifyChanged(true);
            const size_t before = p.tracks.size();
            why.clear();
            check(!bounce::notes(track, 0, nullptr, &why) && !why.isEmpty() && p.tracks.size() == before, "one that plays nothing says so, and nothing changes");
            { auto g = p.lock(); p.clip(clip)->muted = false; }
            a.notifyChanged(true);
        }
        // The application stopped while it was being opened: the song opens all the same
        {
            QSettings s;
            const QVariant heldBefore = s.value("plugins/held");
            const QByteArray saved = p.track(track)->pluginState;
            const QJsonObject song = p.toJson();
            s.setValue("plugins/opening", QVariantMap { { "path", found[1].path }, { "process", 0 } });
            guard::begin();
            check(guard::isHeld(found[1].path) && !guard::isHeld(found[0].path) && !s.contains("plugins/opening"), "a plugin that stopped the application is remembered");
            QStringList told;
            const auto heard = QObject::connect(&a.engine(), &AudioEngine::pluginsHeld, [&](const QStringList& names) { told = names; });
            a.newProject(QString());
            { auto g = p.lock(); p.fromJson(song); }
            a.notifyChanged(true);
            QCoreApplication::processEvents();
            a.engine().storePluginStates();
            check(!a.engine().trackPlugin(track) && told.size() == 1 && p.track(track) && p.track(track)->pluginState == saved && !saved.isEmpty(), "the song opens without it, says so, and keeps its settings");
            guard::release();
            a.engine().retryPlugins();
            check(a.engine().trackPlugin(track) && render() > 0.05f && !s.contains("plugins/opening"), "it is opened again when it is wanted, and heard");
            // Another window of the application that is opening one now is not a crash
            s.setValue("plugins/opening", QVariantMap { { "path", found[1].path }, { "process", QCoreApplication::applicationPid() } });
            guard::begin();
            check(guard::isHeld(found[1].path), "a mark that this very process could not have left is an old one");
            guard::release();
            s.remove("plugins/opening");
            if (heldBefore.isValid()) s.setValue("plugins/held", heldBefore);
            QObject::disconnect(heard);
        }
        // Its other output on a track of its own
        const auto level = [&](int id) { return std::max(a.engine().trackPeak(id, 0), a.engine().trackPeak(id, 1)); };
        int bus;
        { auto g = p.lock(); p.track(track)->effects.clear(); bus = outputs::add(p, track, 1, QStringLiteral("Ring")); p.clips.clear(); }
        a.notifyChanged(true);
        for (int i = 0; i < 20; ++i) render();       // the meters fall
        const float ring = render();
        check(bus && p.trackIndex(bus) == p.trackIndex(track) + 1 && ring > 0.1f && ring < 0.26f && level(track) < 1e-6f && level(bus) > 0.1f, "another output of an instrument is heard on its own track");
        const auto with = [&](auto&& change) { { auto g = p.lock(); change(*p.track(track), *p.track(bus)); } a.notifyChanged(false); render(); const float now = render(); { auto g = p.lock(); for (Track* t : { p.track(track), p.track(bus) }) t->muted = t->solo = false; } return now; };
        check(with([](Track& t, Track&) { t.muted = true; }) < 1e-6f && with([](Track&, Track& b) { b.muted = true; }) < 1e-6f && std::abs(with([](Track& t, Track&) { t.solo = true; }) - ring) < 1e-4f && std::abs(with([](Track&, Track& b) { b.solo = true; }) - ring) < 1e-4f, "it is silent and in solo with the instrument, or alone");
        check(back.fromJson(p.toJson()) && back.track(bus) && back.track(bus)->outputOf == track && back.track(bus)->outputPair == 1, "it is saved");
        QString why;
        check(!freeze::track(track, [](double) { return true; }, &why) && !why.isEmpty(), "such an instrument is not frozen: its other tracks would be silent");
        const int copy = duplicateTrack(track);
        const auto copied = outputs::of(p, copy);
        check(copy && copied.size() == 1 && outputs::of(p, track) == std::vector<int> { bus } && p.trackIndex(copy) == p.trackIndex(bus) + 1 && p.trackIndex(copied[0]) == p.trackIndex(copy) + 1, "the copy of an instrument has its outputs too");
        const size_t before = p.tracks.size();
        { auto g = p.lock(); p.removeTrack(copy); }
        check(p.tracks.size() == before - 2 && p.track(bus), "they go away with it");
        { auto g = p.lock(); p.track(bus)->outputOf = 9999; }
        check(back.fromJson(p.toJson()) && back.track(bus)->outputOf == 0, "the output of nothing is a plain bus");
        a.engine().shutdown();
    }
    App::destroy();
    fprintf(stderr, failures ? "%d failure(s)\n" : "VST2: everything is fine\n", failures);
    return failures;
}

} // namespace halfstar
