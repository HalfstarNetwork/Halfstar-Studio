// Halfstar Studio — music production workstation.
// Licensed under the Apache License 2.0, see LICENSE.
#include "core/App.h"
#include "MidiFile.h"
#include "MusicTools.h"
#include "core/Extensions.h"
#include "tests/PluginSelfTest.h"
#include "core/PluginManager.h"
#include "vst/PluginHost.h"
#include <cmath>
#include "core/Presets.h"
#include <QDir>
#include <QJsonDocument>
#include "core/CrashHandler.h"
#include "core/ProjectStore.h"
#include "quick/Studio.h"
#include "quick/IconProvider.h"
#include "quick/Items.h"
#include "quick/Controllers.h"
#include "quick/SequencerView.h"
#include "quick/ArrangementView.h"
#include "quick/PianoRollView.h"
#include "quick/Instrument.h"
#include "quick/Browser.h"
#include "quick/Export.h"
#include "quick/Settings.h"
#include "quick/Plugins.h"
#include "quick/Looks.h"
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QtQml>
#include <QWKQuick/qwkquickglobal.h>
#include "ui/SplashScreen.h"
#include <QElapsedTimer>
#include <memory>
#include <algorithm>
#include "ui/Theme.h"

#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QFont>
#include <QMessageBox>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QMouseEvent>
#include <QNativeGestureEvent>
#include <QCursor>

int main(int argc, char* argv[]) {
    QApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
    halfstar::Theme::applyScaleSetting();
    QApplication::setAttribute(Qt::AA_DontCreateNativeWidgetSiblings);   // required by QWindowKit
    // Qt Quick: Basic style, customised in qml/ (no platform style)
    qputenv("QT_QUICK_CONTROLS_STYLE", "Basic");
    QApplication app(argc, argv);
    {
        QString music = QStandardPaths::writableLocation(QStandardPaths::MusicLocation);
        if (music.isEmpty()) music = QDir::homePath();
        halfstar::CrashHandler::install(music + QStringLiteral("/Halfstar Studio/Crash Reports"));
    }
    QApplication::setOrganizationName(QStringLiteral("Halfstar"));
    QApplication::setApplicationName(QStringLiteral("Halfstar Studio"));
    QApplication::setApplicationVersion(QStringLiteral(HALFSTAR_VERSION));
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/icons/halfstar.png")));
    QApplication::setStyle(QStringLiteral("Fusion"));

    {
        // --appearance Dark|Light|System (screenshots, tests)
        const QStringList args0 = QApplication::arguments();
        const int ai = int(args0.indexOf(QStringLiteral("--appearance")));
        const QString mode = ai > 0 && ai + 1 < args0.size() ? args0[ai + 1] : QSettings().value("ui/appearance", QStringLiteral("System")).toString();
        halfstar::Theme::instance().apply(mode);
    }

    const QStringList early = QApplication::arguments();
    // --splash <file.png>: renders the splash screen to an image (documentation, tests)
    if (const int i = int(early.indexOf(QStringLiteral("--splash"))); i > 0 && i + 1 < early.size())
        return halfstar::SplashScreen::render(QStringLiteral("Loading plugins…")).save(early[i + 1]) ? 0 : 1;
    const bool headless = early.contains(QStringLiteral("--export")) || early.contains(QStringLiteral("--screenshot")) ||
                          std::any_of(early.begin(), early.end(), [](const QString& a) { return a.startsWith(QStringLiteral("--selftest")); });
    std::unique_ptr<halfstar::SplashScreen> splash;
    QElapsedTimer splashClock;
    if (!headless && QSettings().value("ui/showSplash", true).toBool()) {
        splash = std::make_unique<halfstar::SplashScreen>();
        splash->show();
        splashClock.start();
        splash->setStatus(QStringLiteral("Loading plugins and sound libraries…"));
    }

    halfstar::App::create();

    // Automation modes (tests, continuous integration)
    //   --export <file.wav|.mp3>   renders the demo project and exits
    //   --screenshot <file.png>    grabs the main window and exits
    const QStringList args = QApplication::arguments();
    //   --selftest-tools            checks chords, arpeggiator, generators, MIDI files and presets
    if (args.contains(QStringLiteral("--selftest-tools"))) {
        using namespace halfstar;
        int failures = 0;
        auto check = [&](bool ok, const char* what) { fprintf(stderr, "%s %s\n", ok ? "PASS" : "FAIL", what); failures += !ok; };
        const auto minor = music::chordKeys(57, music::Chord::Minor, 0, ScaleType::None);
        check(minor == std::vector<int>({ 57, 60, 64 }), "A minor chord");
        std::vector<Note> chord;
        for (int k : minor) chord.push_back({ 0, PPQ * 4, k, 0.8f, 1, false });
        const auto arp = music::arpeggiate(chord, music::ArpMode::Up, PPQ / 4);
        check(arp.size() == 16 && arp[0].key == 57 && arp[1].key == 60 && arp[3].key == 57, "arpeggiator up 1/16");
        const auto hats = music::generateHats(music::HatStyle::Trap, 32, 3);
        check(!hats.empty() && hats.back().start < 32 * TICKS_PER_STEP, "hi-hat generator");
        const auto kicks = music::generateKicks(music::KickStyle::Drill, 32, 3);
        check(!kicks.empty() && kicks.front().start == 0, "kick generator");
        auto q = arp;
        for (auto& n : q) n.start += 5;
        music::quantize(q, PPQ / 4);
        check(q[2].start == arp[2].start, "quantize");
        const QString mid = QDir::temp().filePath(QStringLiteral("halfstar-selftest.mid"));
        QString err;
        std::vector<midi::Track> out { { QStringLiteral("Keys"), arp }, { QStringLiteral("Hats"), hats } };
        check(midi::write(mid, out, 143, &err), "write MIDI");
        std::vector<midi::Track> in;
        double bpm = 0;
        check(midi::read(mid, in, &bpm, &err), "read MIDI");
        check(in.size() == 2 && in[0].notes.size() == arp.size() && std::abs(bpm - 143) < 0.01, "MIDI round trip");
        if (in.size() == 2 && !in[0].notes.empty()) check(in[0].notes[5].start == arp[5].start && in[0].notes[5].key == arp[5].key, "MIDI note timing");
        const QString kind = presets::kindFor(EffectType::Reverb);
        check(presets::list(kind).size() >= 3, "factory presets");
        check(presets::save(kind, QStringLiteral("Selftest"), { 0.5f, 0.5f, 1.f, 10.f, 100.f, 0.3f }, &err), "save preset");
        bool found = false;
        for (auto& p : presets::list(kind)) if (p.name == QStringLiteral("Selftest") && !p.factory) { found = true; presets::remove(p); }
        check(found, "list user preset");
        // Native VST3 plugin through the host: Pitch Correct pulls a sharp sine back to A4
        {
            const QString bundle = PluginManager::instance().nativeBundle(nativeProvides(EffectType::PitchCorrect));
            QString perr;
            auto plug = bundle.isEmpty() ? nullptr : PluginHost::load(bundle, false, 48000.f, 512, &perr);
            check(plug != nullptr, "load native VST3 (Pitch Correct)");
            if (plug) {
                const auto& infos = effectParams(EffectType::PitchCorrect);
                auto set = [&](int id, float v) { plug->setParameter(id, infos[size_t(id)].toNorm(v)); };
                set(PitchP::Key, 9); set(PitchP::Scale, 0); set(PitchP::Speed, 0); set(PitchP::Amount, 1); set(PitchP::Mix, 1);
                const double inHz = 440.0 * std::pow(2.0, 0.4 / 12.0); // 40 cents sharp
                std::vector<float> l(512), r(512);
                std::vector<float> out;
                double ph = 0;
                TransportInfo ti;
                for (int b = 0; b < 300; ++b) {
                    for (int i = 0; i < 512; ++i) { l[size_t(i)] = r[size_t(i)] = float(0.5 * std::sin(ph)); ph += 2 * M_PI * inHz / 48000.0; }
                    plug->process(l.data(), r.data(), 512, {}, ti, nullptr, nullptr);
                    if (b >= 150) out.insert(out.end(), l.begin(), l.end());
                }
                int crossings = 0;
                for (size_t i = 1; i < out.size(); ++i) crossings += (out[i - 1] < 0) != (out[i] < 0);
                const double hz = crossings / 2.0 / (double(out.size()) / 48000.0);
                fprintf(stderr, "  pitch in %.1f Hz -> out %.1f Hz\n", inHz, hz);
                check(std::abs(hz - 440.0) < 2.5, "pitch correction to A4");
            }
        }
        fprintf(stderr, failures ? "SELFTEST FAILED\n" : "SELFTEST OK\n");
        return failures ? 1 : 0;
    }
    //   --selftest-plugins          plays every native instrument, effect and factory preset
    if (args.contains(QStringLiteral("--selftest-plugins"))) return halfstar::runPluginSelfTest() ? 1 : 0;
    //   --selftest-projects         exercises the project library (create, save, rename, duplicate, versions)
    if (args.contains(QStringLiteral("--selftest-projects"))) {
        using namespace halfstar;
        auto& a = App::get();
        a.engine().prepareOffline();
        QString err;
        int failures = 0;
        auto check = [&](bool ok, const char* what) { fprintf(stderr, "%s %s %s\n", ok ? "PASS" : "FAIL", what, ok ? "" : qPrintable(err)); failures += !ok; };
        // Leftovers of an interrupted run
        for (const QFileInfo& fi : QDir(ProjectStore::projectsDir()).entryInfoList({ QStringLiteral("Selftest*") }, QDir::Dirs | QDir::NoDotAndDotDot))
            QDir(fi.absoluteFilePath()).removeRecursively();
        const QString p1 = ProjectStore::createProject(QStringLiteral("Selftest Drill"), QStringLiteral("halfstar.drill"), &err);
        check(!p1.isEmpty() && QFileInfo::exists(p1), "create project");
        check(a.openProject(p1, &err), "open project");
        a.commit(QStringLiteral("edit"));
        check(a.saveProject(p1, &err), "save project");
        check(a.saveProject(p1, &err), "save again");
        check(!ProjectStore::versions(p1).isEmpty(), "versions kept");
        const QString dup = ProjectStore::duplicateProject(p1, &err);
        check(QFileInfo::exists(dup), "duplicate");
        QString renamed;
        check(ProjectStore::renameProject(dup, QStringLiteral("Selftest Renamed"), &renamed, &err) && QFileInfo::exists(renamed), "rename");
        int found = 0;
        for (auto& i : ProjectStore::listProjects()) found += i.title.startsWith(QStringLiteral("Selftest"));
        check(found >= 2, "list projects");
        a.newProject(QStringLiteral("halfstar.house"));
        check(a.saveAsNew(QStringLiteral("Selftest Afro"), &err), "save untitled as new");

        // Projects from before tracks existed open as tracks with linked clips
        {
            const QByteArray v1 = R"({"format":"halfstar-studio","version":1,"bpm":120,
                "channels":[{"id":1,"name":"Kick","type":0,"mixer":1},{"id":2,"name":"Keys","type":2,"mixer":2}],
                "patterns":[{"id":3,"name":"A","steps":16,"notes":{"1":[[0,24,60,0.9,1,0]],"2":[[0,96,64,0.8,1,0]]}}],
                "lanes":[{"name":"Track 1"}],
                "clips":[{"id":4,"type":0,"lane":0,"start":0,"length":384,"pattern":3},{"id":5,"type":0,"lane":0,"start":384,"length":384,"pattern":3}],
                "mixer":[{"name":"Master"},{"name":"Kick"},{"name":"Keys"}]})";
            Project old;
            const bool ok = old.fromJson(QJsonDocument::fromJson(v1).object());
            int kickClips = 0;
            for (auto& c : old.clips) kickClips += c.track == 1;
            check(ok && old.tracks.size() == 2 && kickClips == 2 && old.patterns.size() == 2, "open a version 1 project");
            check(ok && old.linkedCount(old.clips.front().patternId) == 2, "converted clips are linked");
        }
        // Playback of an empty project advances normally and loops on the section
        {
            a.newProject(QStringLiteral("halfstar.basic"));
            a.engine().prepareOffline();
            a.engine().setPosition(0);
            a.engine().play();
            std::vector<float> buf(2 * 480);
            double last = 0, maxStep = 0;
            bool wrapped = false;
            for (int i = 0; i < 400; ++i) { // 4 seconds at 48 kHz
                a.engine().audioCallback(buf.data(), 480);
                const double pos = a.engine().positionTicks();
                if (pos < last) wrapped = true; else maxStep = std::max(maxStep, pos - last);
                last = pos;
            }
            a.engine().stop();
            const double expected = 120.0 * PPQ / 60.0 * 480 / 48000.0; // ticks per callback
            check(wrapped && maxStep < expected * 1.5, "loop playback runs at the right speed");
        }
        App::destroy();
        return failures ? 1 : 0;
    }
    const int exportIdx = int(args.indexOf(QStringLiteral("--export")));
    if (exportIdx > 0 && exportIdx + 1 < args.size()) {
        auto& a = halfstar::App::get();
        a.engine().prepareOffline(); // no sound card needed to render
        // --template <id>: what to render (default: the Trap starter)
        const int ti = int(args.indexOf(QStringLiteral("--template")));
        a.newProject(ti > 0 && ti + 1 < args.size() ? args[ti + 1] : QStringLiteral("halfstar.trap"));
        halfstar::AudioEngine::ExportOptions opt;
        opt.wavPath = args[exportIdx + 1];
        if (opt.wavPath.endsWith(".mp3")) { opt.mp3Path = opt.wavPath; opt.wavPath.clear(); }
        QString e;
        const bool ok = a.engine().exportSong(opt, nullptr, &e);
        if (!ok) fprintf(stderr, "Export failed: %s\n", qPrintable(e));
        a.engine().shutdown();
        halfstar::App::destroy();
        return ok ? 0 : 1;
    }
    QString err;
    if (splash) splash->setStatus(QStringLiteral("Starting the audio engine…"));
    const bool audioOk = halfstar::App::get().engine().start(&err);
    if (splash) splash->setStatus(QStringLiteral("Opening the workspace…"));

    if (args.contains(QStringLiteral("--screenshot"))) app.setProperty("automation", true);
    int code;
    {
        // Qt Quick interface
        auto* studio = new halfstar::Studio(&app);
        auto* palette = new halfstar::Palette(&app);
        qmlRegisterSingletonInstance("Halfstar.Core", 1, 0, "Studio", studio);
        qmlRegisterSingletonInstance("Halfstar.Core", 1, 0, "Theme", palette);
        qmlRegisterSingletonInstance("Halfstar.Core", 1, 0, "Params", new halfstar::ParamBridge(&app));
        qmlRegisterSingletonInstance("Halfstar.Core", 1, 0, "Mixer", new halfstar::MixerController(&app));
        qmlRegisterSingletonInstance("Halfstar.Core", 1, 0, "Prefs", new halfstar::SettingsController(studio));
        qmlRegisterSingletonInstance("Halfstar.Core", 1, 0, "Plugins", new halfstar::PluginsController(studio));
        qmlRegisterType<halfstar::StyleSpec>("Halfstar.Style", 1, 0, "Style");
        auto* looks = new halfstar::LookManager(studio);
        qmlRegisterSingletonInstance("Halfstar.Core", 1, 0, "Looks", looks);
        // --look <name>: start with a style (screenshots; Qt itself uses --style)
        if (const int si = int(args.indexOf(QStringLiteral("--look"))); si > 0 && si + 1 < args.size()) looks->setStyle(args[si + 1]);
        qmlRegisterType<halfstar::KnobItem>("Halfstar.Core", 1, 0, "Knob");
        qmlRegisterType<halfstar::FaderItem>("Halfstar.Core", 1, 0, "Fader");
        qmlRegisterType<halfstar::TrackListModel>("Halfstar.Core", 1, 0, "TrackList");
        qmlRegisterType<halfstar::SequencerView>("Halfstar.Core", 1, 0, "SequencerView");
        qmlRegisterType<halfstar::ArrangementView>("Halfstar.Core", 1, 0, "ArrangementView");
        qmlRegisterType<halfstar::PianoRollView>("Halfstar.Core", 1, 0, "PianoRollView");
        qmlRegisterType<halfstar::VelocityView>("Halfstar.Core", 1, 0, "VelocityView");
        qmlRegisterType<halfstar::InstrumentController>("Halfstar.Core", 1, 0, "InstrumentController");
        qmlRegisterType<halfstar::WaveformItem>("Halfstar.Core", 1, 0, "WaveformItem");
        qmlRegisterType<halfstar::BrowserModel>("Halfstar.Core", 1, 0, "BrowserModel");
        qmlRegisterType<halfstar::ExportController>("Halfstar.Core", 1, 0, "ExportController");
        QQmlApplicationEngine engine;
        QWK::registerTypes(&engine);
        engine.addImageProvider(QStringLiteral("icons"), new halfstar::IconProvider);
        engine.addImportPath(QStringLiteral("qrc:/"));
        engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
        if (engine.rootObjects().isEmpty()) return 1;
        auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().constFirst());
        // Three-finger swipe (where the system passes it on): next / previous tab
        struct SwipeFilter : QObject {
            halfstar::Studio* studio;
            explicit SwipeFilter(halfstar::Studio* s, QObject* parent) : QObject(parent), studio(s) {}
            bool eventFilter(QObject* o, QEvent* e) override {
                if (e->type() == QEvent::NativeGesture) {
                    auto* g = static_cast<QNativeGestureEvent*>(e);
                    if (g->gestureType() == Qt::SwipeNativeGesture) {
                        // value: angle of the swipe in degrees (0 = towards the right, 180 = towards the left)
                        const double a = g->value();
                        if (std::abs(a) < 45) emit studio->tabSwipe(-1);
                        else if (std::abs(a - 180) < 45) emit studio->tabSwipe(1);
                        return true;
                    }
                }
                return QObject::eventFilter(o, e);
            }
        };
        if (window) window->installEventFilter(new SwipeFilter(studio, window));
        if (splash) {
            // Keep the splash readable for a moment, even on fast machines
            while (splashClock.elapsed() < 1400) QApplication::processEvents(QEventLoop::ExcludeUserInputEvents, 30);
            splash->close();
            splash.reset();
        }
        if (!audioOk)
            QMessageBox::warning(nullptr, QStringLiteral("Audio"), QStringLiteral("%1\nYou can still compose and export.").arg(err));
        if (args.size() > 1 && QFileInfo::exists(args[1])) studio->openProject(args[1]);
        const int shotIdx = int(args.indexOf(QStringLiteral("--screenshot")));
        // --template <id>: start from a template; --tab <panel>: show a panel; --instrument: open the first instrument
        if (const int ti = int(args.indexOf(QStringLiteral("--template"))); ti > 0 && ti + 1 < args.size())
            halfstar::App::get().newProject(args[ti + 1]);
        // --select <track name>: select that track (the Piano roll then shows its clip)
        int selected = 0;
        if (const int si = int(args.indexOf(QStringLiteral("--select"))); si > 0 && si + 1 < args.size()) {
            auto& a = halfstar::App::get();
            { auto g = a.project().lock(); for (auto& t : a.project().tracks) if (t.name == args[si + 1]) { selected = t.id; break; } }
            if (selected) a.selectTrack(selected);
        }
        if (const int pi = int(args.indexOf(QStringLiteral("--tab"))); pi > 0 && pi + 1 < args.size()) emit studio->panelRequested(args[pi + 1]);
        // --browser <0|1|2>: page of the Browser (screenshots)
        if (const int bi = int(args.indexOf(QStringLiteral("--browser"))); bi > 0 && bi + 1 < args.size()) emit studio->browserPageRequested(args[bi + 1].toInt());
        if (args.contains(QStringLiteral("--instrument"))) {
            auto& a = halfstar::App::get();
            int id = selected;
            if (!id) { auto g = a.project().lock(); for (auto& t : a.project().tracks) if (t.isInstrument()) { id = t.id; break; } }
            if (id) a.openInstrument(id);
        }
        if (args.contains(QStringLiteral("--home"))) emit studio->homeRequested();
        if (args.contains(QStringLiteral("--palette"))) emit studio->paletteRequested();
        if (const int di = int(args.indexOf(QStringLiteral("--dialog"))); di > 0 && di + 1 < args.size()) emit studio->dialogRequested(args[di + 1]);
        if (args.contains(QStringLiteral("--new-project"))) emit studio->newProjectRequested();
        if (shotIdx > 0 && shotIdx + 1 < args.size()) {
            const QString out = args[shotIdx + 1];
            // keep the (virtual) pointer off the window so no tooltip or hover shows in the picture
            if (window) {
                QCursor::setPos(window->screen(), QPoint(-500, -500));
                QMouseEvent leave(QEvent::MouseMove, QPointF(-500, -500), QPointF(-500, -500), QPointF(-500, -500),
                                  Qt::NoButton, Qt::NoButton, Qt::NoModifier);
                QCoreApplication::sendEvent(window, &leave);
            }
            QTimer::singleShot(1500, &app, [window, out] {
                if (window) window->grabWindow().save(out);
                QApplication::quit();
            });
        } else if (!headless) {
            QTimer::singleShot(600, studio, [studio] {
                const QString last = QSettings().value("project/last").toString();
                if (halfstar::App::get().projectPath().isEmpty() && QSettings().value("ui/reopenLast", false).toBool() && QFileInfo::exists(last))
                    studio->openProject(last);
                else if (QSettings().value("ui/showHome", true).toBool() && halfstar::App::get().projectPath().isEmpty())
                    emit studio->homeRequested();
                studio->showSponsorIfNeeded();
            });
        }
        code = app.exec();
    }
    halfstar::App::get().engine().shutdown();
    halfstar::App::destroy();
    return code;
}
