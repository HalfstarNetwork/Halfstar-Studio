// Halfstar Studio — music production workstation.
// Licensed under the Apache License 2.0, see LICENSE.
#include "core/App.h"
#include "MidiFile.h"
#include "MusicTools.h"
#include "Songwriter.h"
#include "Words.h"
#include "core/Arranging.h"
#include "core/Extensions.h"
#include "tests/ChordsSelfTest.h"
#include "tests/EditorSelfTest.h"
#include "tests/BugSelfTest.h"
#include "tests/DamageSelfTest.h"
#include "tests/EngineSelfTest.h"
#include "tests/LyricsSelfTest.h"
#include "tests/ModulationSelfTest.h"
#include "tests/NoteEffectSelfTest.h"
#include "tests/OnlineSelfTest.h"
#include "tests/PluginSelfTest.h"
#include "tests/ProjectFilesSelfTest.h"
#include "tests/SamplingSelfTest.h"
#include "tests/ScoreSelfTest.h"
#include "tests/ExchangeSelfTest.h"
#include "tests/SessionSelfTest.h"
#include "tests/SongSelfTest.h"
#include "tests/StressSelfTest.h"
#include "tests/Vst2SelfTest.h"
#include "core/PluginManager.h"
#include "net/HalfstarAccount.h"
#include "vst/PluginHost.h"
#include <cmath>
#include <functional>
#include <tuple>
#include <random>
#include "core/Presets.h"
#include <QDir>
#include <QJsonDocument>
#include "core/CrashHandler.h"
#include "core/ProjectStore.h"
#include "ui/widgets/Meter.h"
#include "quick/Pointers.h"
#include "quick/Hints.h"
#include "quick/Studio.h"
#include "quick/IconProvider.h"
#include "quick/Items.h"
#include "quick/ArrangementExtras.h"
#include "quick/ClipController.h"
#include "quick/NotesController.h"
#include "quick/MixesController.h"
#include "quick/NoteEffectsController.h"
#include "quick/CommunityController.h"
#include "quick/ControlController.h"
#include "quick/Controllers.h"
#include "quick/LfoItem.h"
#include "quick/TakesItem.h"
#include "quick/ProjectFilesController.h"
#include "quick/ShareController.h"
#include "quick/ShortcutController.h"
#include "quick/PluginBrowser.h"
#include "quick/PluginSettings.h"
#include "quick/ReferenceController.h"
#include "quick/SectionController.h"
#include "quick/EffectGraphItem.h"
#include "quick/SpectrumItem.h"
#include "quick/StepGraph.h"
#include "core/ClipEditing.h"
#include "core/Keymap.h"
#include "core/Section.h"
#include "quick/SequencerView.h"
#include "quick/ArrangementView.h"
#include "quick/PianoRollView.h"
#include "quick/Instrument.h"
#include "quick/WaveformItem.h"
#include "quick/PluginEditorItem.h"
#include "quick/SongPreview.h"
#include "vst/PluginGuard.h"
#include "vst/PluginScanner.h"
#include "quick/GuideController.h"
#include "quick/PadsController.h"
#include "quick/SongPictureItem.h"
#include "quick/WaveShapeItem.h"
#include "quick/SoundMapItem.h"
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
#include <array>
#include <memory>
#include <algorithm>
#include "ui/Theme.h"
#include "ui/TrackActions.h"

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
    // --describe-plugin <file> <answer>: says what a plugin is, in a process of its own (PluginScanner)
    if (const QStringList a = QApplication::arguments(); a.size() == 4 && a[1] == QStringLiteral("--describe-plugin")) return halfstar::PluginScanner::describe(a[2], a[3]);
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
        return halfstar::SplashScreen::render().save(early[i + 1]) ? 0 : 1;
    const bool headless = early.contains(QStringLiteral("--export")) || early.contains(QStringLiteral("--screenshot")) ||
                          std::any_of(early.begin(), early.end(), [](const QString& a) { return a.startsWith(QStringLiteral("--selftest")); });
    std::unique_ptr<halfstar::SplashScreen> splash;
    QElapsedTimer splashClock;
    if (!headless && QSettings().value("ui/showSplash", true).toBool()) {
        splash = std::make_unique<halfstar::SplashScreen>();
        splash->open();
        splashClock.start();
    }

    if (!headless) halfstar::guard::begin();
    halfstar::App::create();

    // Automation modes (tests, continuous integration)
    //   --export <file.wav|.mp3|.flac>   renders the demo project and exits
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
        const midi::Time played { 143, { { 384, 90, false }, { 768, 120, true }, { 1536, 160, false } }, { 6, 8 } };
        check(midi::write(mid, out, played, &err), "write MIDI");
        std::vector<midi::Track> in;
        midi::Time time;
        check(midi::read(mid, in, &time, &err), "read MIDI");
        check(in.size() == 2 && in[0].notes.size() == arp.size() && std::abs(time.bpm - 143) < 0.01, "MIDI round trip");
        {
            const TempoMap wrote(played.bpm, played.tempos), got(time.bpm, time.tempos);
            check(time.meter == played.meter && std::abs(got.bpmAt(500) - 90) < 0.01 && std::abs(got.bpmAt(1600) - 160) < 0.01 && std::abs(got.secondsAt(2000) - wrote.secondsAt(2000)) < 0.05, "MIDI: time signature and tempos");
            Project song;
            song.clear();
            const int track = song.addTrack(TrackKind::Instrument, InstrumentType::Synth, QStringLiteral("Tune")).id;
            Clip& c = song.addNoteClip(track, 384, 700, 288);
            c.transpose = 2;
            c.offset = 96;
            Note a, b, off;
            a.start = 0; b.start = 192; b.length = 400; off.start = 100; off.mute = true;
            song.pattern(c.patternId)->notes = { a, b, off };
            const auto notes = arranging::songNotes(song, track);
            check(notes.size() == 5 && notes[0].start == 480 && notes[0].length == 96 && notes[0].key == 62 && notes[1].start == 576 && notes.back().start + notes.back().length <= 1084, "the notes of a song, repeats included");
        }
        if (in.size() == 2 && !in[0].notes.empty()) check(in[0].notes[5].start == arp[5].start && in[0].notes[5].key == arp[5].key, "MIDI note timing");
        // Damaged files, and songs whose instruments share one track
        {
            QByteArray song("MThd\0\0\0\6\0\0\0\1\0\x60MTrk\0\0\0\x14", 22);
            song.append(QByteArray("\0\x90\x3c\x64\0\x99\x24\x64\x60\x80\x3c\0\0\x89\x24\0\0\xff\x2f\0", 20));
            const auto store = [&](const QByteArray& b) { QFile f(mid); if (f.open(QIODevice::WriteOnly)) f.write(b); };
            store(song);
            std::vector<midi::Track> parts;
            check(midi::read(mid, parts, &time, &err) && parts.size() == 2 && parts[0].notes.size() == 1 && parts[1].notes[0].key == 36, "a one-track song gives one track per channel");
            std::mt19937 rng(3);
            for (int i = 0; i < 3000; ++i) {
                QByteArray broken = song;
                for (int k = 0; k < 4; ++k) broken[qsizetype(rng() % unsigned(broken.size()))] = char(rng());
                broken.truncate(qsizetype(rng() % unsigned(broken.size() + 1)));
                if (i % 5 == 0 && broken.size() > 22) for (int k = 0; k < 4; ++k) broken[18 + k] = char(0xff);
                store(broken);
                parts.clear();
                midi::read(mid, parts, &time, &err);
            }
            check(true, "damaged MIDI files are refused without harm");
        }
        // FLAC: what is read back is what was written, to the last bit
        if (const auto* flac = Extensions::get().encoder(QStringLiteral("flac"))) {
            const QString file = QDir::temp().filePath(QStringLiteral("halfstar-selftest.flac"));
            const auto roundTrip = [&](int bits, const std::vector<float>& l, const std::vector<float>& r) {
                if (!flac->encode(file, l.data(), r.data(), l.size(), 48000, bits, &err)) return false;
                const SamplePtr s = SampleCache::decodeFile(file, 48000);
                if (!s || s->left.size() != l.size()) return false;
                const float close = bits == 24 ? 1.01f / (1 << 23) : 2.6f / (1 << 15);     // rounding, and the noise of 16 bits
                for (size_t i = 0; i < l.size(); ++i) if (std::abs(s->left[i] - std::clamp(l[i], -1.f, 1.f)) > close || std::abs(s->right[i] - std::clamp(r[i], -1.f, 1.f)) > close) return false;
                return true;
            };
            std::vector<float> l(70001), r(70001);
            unsigned seed = 1;
            const auto noise = [&] { seed = seed * 1664525u + 1013904223u; return float(int(seed)) / 2147483648.f; };
            const auto fill = [&](const std::function<std::pair<float, float>(size_t)>& at) { for (size_t i = 0; i < l.size(); ++i) std::tie(l[i], r[i]) = at(i); };
            fill([](size_t i) { return std::pair(0.5f * float(std::sin(double(i) * 0.05)), 0.4f * float(std::sin(double(i) * 0.051 + 1))); });
            check(roundTrip(24, l, r) && roundTrip(16, l, r), "FLAC: a melody");
            check(QFileInfo(file).size() < 70001 * 4 * 0.7, "FLAC: smaller than WAV");
            fill([&](size_t) { return std::pair(noise() * 1.2f, noise() * 1.2f); });
            check(roundTrip(24, l, r) && roundTrip(16, l, r), "FLAC: loud noise, over the limit");
            fill([&](size_t i) { return i % 20000 < 9000 ? std::pair(0.f, 0.f) : std::pair(i % 7000 < 50 ? 1.f : 0.f, i % 5000 < 3 ? -1.f : 1e-4f); });
            check(roundTrip(24, l, r) && roundTrip(16, l, r), "FLAC: silence and clicks");
            l.resize(3);
            r.resize(3);
            check(roundTrip(24, l, r), "FLAC: three samples");
        }
        // Songwriter: everything it writes is in key and in time
        {
            const songwriter::Key key(9, ScaleType::Minor, true); // A minor
            auto inKey = [&](const std::vector<Note>& n) {
                return !n.empty() && std::all_of(n.begin(), n.end(), [&](const Note& x) { return noteInScale(x.key, 9, ScaleType::Minor) && x.start >= 0 && x.length > 0; });
            };
            bool ok = true;
            for (const auto& p : songwriter::progressions()) ok &= inKey(songwriter::writeProgression(p, 9, ScaleType::Minor));
            check(ok, "chord progressions stay in key");
            const auto chordNotes = songwriter::writeProgression(songwriter::progressions().front(), 9, ScaleType::Minor); // i VI III VII
            const auto spans = songwriter::findChords(chordNotes, 4 * TICKS_PER_BAR);
            check(spans.size() == 4 && spans[0].root == 9 && spans[1].root == 5 && spans[2].root == 0 && spans[3].root == 7, "chords are recognized");
            ok = true;
            for (int i = 0; i < int(songwriter::BassStyle::Count); ++i)
                for (unsigned sd = 1; sd < 6; ++sd) {
                    const auto bass = songwriter::writeBass(songwriter::BassStyle(i), spans, key, sd);
                    ok &= !bass.empty() && std::all_of(bass.begin(), bass.end(), [](const Note& n) { return n.key >= 20 && n.key < 60 && n.start + n.length <= 4 * TICKS_PER_BAR; });
                }
            check(ok, "basslines stay low and in the clip");
            ok = true;
            {
                std::vector<Note> line(3);
                for (int i = 0; i < 3; ++i) { line[size_t(i)].start = i * PPQ; line[size_t(i)].key = std::array { 69, 71, 72 }[size_t(i)]; }
                auto thirds = line, below = line;
                songwriter::addVoice(thirds, key, 2);
                songwriter::addVoice(below, key, -3);
                check(thirds.size() == 6 && thirds[3].key == 72 && thirds[4].key == 74 && thirds[5].key == 76 && below[3].key == 64 && inKey(thirds) && inKey(below), "a second voice, in the key");
            }
            for (int i = 0; i < int(songwriter::MelodyStyle::Count); ++i)
                for (unsigned sd = 1; sd < 6; ++sd) ok &= inKey(songwriter::writeMelody(songwriter::MelodyStyle(i), spans, key, 4 * TICKS_PER_BAR, sd));
            check(ok, "melodies stay in key");
        }
        // Grooves: every sound exists and every row fits the bar
        {
            bool ok = !Extensions::get().grooves.isEmpty();
            for (const auto& g : Extensions::get().grooves)
                for (const auto& r : g.rows) {
                    const auto* lib = PluginManager::instance().find(r.library);
                    const bool found = lib && QFileInfo::exists(lib->contentDir(QStringLiteral("Sounds/") + r.file));
                    const int steps = int(QString(r.steps).remove(QLatin1Char(' ')).size());
                    if (!found || steps % 16) { ok = false; fprintf(stderr, "  %s: %s (%d steps)\n", qPrintable(g.name), qPrintable(r.file), steps); }
                }
            check(ok, "grooves use existing sounds");
        }
        // Whole-song edits
        {
            Project p;
            p.clear();
            const int t = p.addTrack(TrackKind::Instrument, InstrumentType::Sampler, QStringLiteral("Kick")).id;
            p.addNoteClip(t, 0, 8 * TICKS_PER_BAR, TICKS_PER_BAR);
            p.markers = { { 0, QStringLiteral("Intro") }, { 4 * TICKS_PER_BAR, QStringLiteral("Drop") } };
            arranging::duplicateTime(p, 4 * TICKS_PER_BAR, 8 * TICKS_PER_BAR);
            check(p.songLengthTicks() == 12 * TICKS_PER_BAR && p.markers.size() == 3 && p.markers.back().tick == 8 * TICKS_PER_BAR, "duplicate a song section");
            Project back;
            check(back.fromJson(p.toJson()) && back.markers.size() == 3 && back.markers[1].name == QStringLiteral("Drop"), "sections are saved");
            {
                Project q;
                q.fromJson(p.toJson());
                arranging::removeTime(q, 4 * TICKS_PER_BAR, 6 * TICKS_PER_BAR);     // the first half of the first drop
                check(q.markers.size() == 3 && q.markers[1].name == QStringLiteral("Drop") && q.markers[1].tick == 4 * TICKS_PER_BAR, "a section that is cut short keeps its name");
            }
            arranging::removeTime(p, 0, 4 * TICKS_PER_BAR);
            check(p.songLengthTicks() == 8 * TICKS_PER_BAR && p.markers.size() == 2 && p.markers.front().name == QStringLiteral("Drop"), "delete a song section");
        }
        // Tracks with instruments the core does not know by name
        {
            Project p;
            p.clear();
            Track& t = p.addTrack(TrackKind::Instrument, instrumentForFeature(QStringLiteral("instrument:FM")), QStringLiteral("Log drum"));
            check(!t.params.empty() && presets::applyNamed(QStringLiteral("FM"), QStringLiteral("Log drum"), t.params), "preset of a run-time instrument");
            const auto saved = t.params;
            Track& gone = p.addTrack(TrackKind::Instrument, instrumentForFeature(QStringLiteral("instrument:Not installed")), QStringLiteral("Gone"));
            gone.params = { 0.25f, 3.f };
            Project back;
            check(back.fromJson(p.toJson()) && back.tracks[0].params == saved && instrumentName(back.tracks[0].type) == QStringLiteral("FM"), "run-time instrument is saved");
            check(back.tracks[1].params == std::vector<float>({ 0.25f, 3.f }) && nativeProvides(back.tracks[1].type) == QStringLiteral("instrument:Not installed"),
                  "settings of a missing plugin are kept");
        }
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
        // Shortcuts: every preset is usable, and no key ever belongs to two commands
        {
            Keymap map;
            bool ok = true;
            for (const QString& preset : Keymap::presets()) {
                map.usePreset(preset);
                QSet<QString> keys;
                for (const auto& c : Keymap::commands()) {
                    const QString k = map.key(c.id);
                    if (k.isEmpty()) continue;
                    if (keys.contains(k) || !Keymap::problem(k).isEmpty() || QKeySequence::fromString(k).toString(QKeySequence::PortableText) != k) { ok = false; fprintf(stderr, "  %s: %s %s\n", qPrintable(preset), qPrintable(c.id), qPrintable(k)); }
                    keys << k;
                }
                ok &= map.preset() == preset;
            }
            check(ok, "shortcuts of every preset");
            map.usePreset(QStringLiteral("Ableton Live"));
            check(map.key("record") == "F9" && map.key("mixer") == "Ctrl+Alt+M" && map.key("save") == "Ctrl+S", "a preset changes some keys and keeps the others");
            map.usePreset(QStringLiteral("Halfstar Studio"));
            check(map.set("loop", "Ctrl+S") == "save" && map.key("save").isEmpty() && map.key("loop") == "Ctrl+S" && map.preset().isEmpty(), "a key moves from one command to another");
            map.reset("save");
            check(map.key("save") == "Ctrl+S" && map.key("loop").isEmpty(), "a command takes its usual key back");
            check(!Keymap::problem("M").isEmpty() && !Keymap::problem("Shift+M").isEmpty() && !Keymap::problem("Ctrl+C").isEmpty() && !Keymap::problem("Del").isEmpty() && Keymap::problem("Space").isEmpty() && Keymap::problem("Ctrl+M").isEmpty() && Keymap::problem("F12").isEmpty(), "keys that play notes or edit are refused");
        }
        fprintf(stderr, failures ? "SELFTEST FAILED\n" : "SELFTEST OK\n");
        return failures ? 1 : 0;
    }
    //   --selftest-engine           timing, solo, fades and delay compensation, measured on the sound
    if (args.contains(QStringLiteral("--selftest-engine"))) return halfstar::runEngineSelfTest() ? 1 : 0;
    //   --selftest-notefx           note effects: arpeggiator, chords, echoes...
    if (args.contains(QStringLiteral("--selftest-notefx"))) return halfstar::runNoteEffectSelfTest() ? 1 : 0;
    //   --selftest-bugs             bugs that were fixed and must not come back
    if (args.contains(QStringLiteral("--selftest-bugs"))) return halfstar::runBugSelfTest() ? 1 : 0;
    //   --selftest-editors          mouse gestures in the editors
    if (args.contains(QStringLiteral("--selftest-editors"))) return halfstar::runEditorSelfTest() ? 1 : 0;
    //   --selftest-plugins          plays every native instrument, effect and factory preset
    if (args.contains(QStringLiteral("--selftest-plugins"))) return halfstar::runPluginSelfTest() ? 1 : 0;
    //   --selftest-sampling         tempo, key and note of sounds, the sampler, edits of sounds
    if (args.contains(QStringLiteral("--selftest-sampling"))) return halfstar::runSamplingSelfTest() ? 1 : 0;
    //   --selftest-online           sign-in, archives and the community registry (no internet needed)
    if (args.contains(QStringLiteral("--selftest-online"))) return halfstar::runOnlineSelfTest() ? 1 : 0;
    //   --selftest-sessions         several people on one project, over this computer's own network
    if (args.contains(QStringLiteral("--selftest-sessions"))) return halfstar::runSessionSelfTest() ? 1 : 0;
    //   --selftest-modulation       macros, LFOs and MIDI controllers
    if (args.contains(QStringLiteral("--selftest-modulation"))) return halfstar::runModulationSelfTest() ? 1 : 0;
    //   --selftest-score            notes written on staves, MusicXML, the Score editor
    //   --selftest-exchange [files] projects of other studios (.flp, .als); files: shows what is read
    if (const auto at = args.indexOf(QStringLiteral("--selftest-exchange")); at >= 0) return halfstar::runExchangeSelfTest(args.mid(at + 1)) ? 1 : 0;
    if (args.contains(QStringLiteral("--selftest-score"))) return halfstar::runScoreSelfTest() ? 1 : 0;
    //   --selftest-chords           names, voicings and rhythms of chords, the Chords tab
    if (args.contains(QStringLiteral("--selftest-chords"))) return halfstar::runChordsSelfTest() ? 1 : 0;
    //   --selftest-vst2 [plugin]    hosting VST2 plugins: the small ones made for this, or any other
    if (const int i = int(args.indexOf(QStringLiteral("--selftest-vst2"))); i > 0) return halfstar::runVst2SelfTest(args.mid(i + 1)) ? 1 : 0;
    //   --selftest-song             from a loop to a song: forms, sections, clips
    if (args.contains(QStringLiteral("--selftest-song"))) return halfstar::runSongSelfTest() ? 1 : 0;
    //   --selftest-lyrics           syllables, rhymes, lines that keep their time, LRC, the Lyrics tab
    if (args.contains(QStringLiteral("--selftest-lyrics"))) return halfstar::runLyricsSelfTest() ? 1 : 0;
    //   --selftest-damage [count] [seed]     files damaged at random, of every kind that is read
    if (const int i = int(args.indexOf(QStringLiteral("--selftest-damage"))); i > 0)
        return halfstar::runDamageSelfTest(std::max(1, args.value(i + 1, QStringLiteral("200")).toInt()), args.value(i + 2, QStringLiteral("1")).toUInt()) ? 1 : 0;
    //   --selftest-stress [seconds] [seed]   random edits while the song plays
    if (const int i = int(args.indexOf(QStringLiteral("--selftest-stress"))); i > 0)
        return halfstar::runStressSelfTest(std::max(1, args.value(i + 1, QStringLiteral("20")).toInt()), args.value(i + 2, QStringLiteral("1")).toUInt());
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
        ProjectStore::setPinned(QFileInfo(dup).absoluteFilePath(), true);
        QString renamed;
        check(ProjectStore::renameProject(dup, QStringLiteral("Selftest Renamed"), &renamed, &err) && QFileInfo::exists(renamed), "rename");
        check(ProjectStore::pinned().contains(QFileInfo(renamed).absoluteFilePath()) && !ProjectStore::pinned().contains(QFileInfo(dup).absoluteFilePath()), "a project that is renamed stays pinned");
        ProjectStore::setPinned(QFileInfo(renamed).absoluteFilePath(), false);
        int found = 0;
        for (auto& i : ProjectStore::listProjects()) found += i.title.startsWith(QStringLiteral("Selftest"));
        check(found >= 2, "list projects");
        // Renamed while it is open: its sounds, its history and the next save follow
        {
            check(a.openProject(renamed, &err) && a.saveProject(renamed, &err), "open the renamed project");
            { auto g = a.project().lock(); a.project().tracks[0].volume = 0.33f; }
            a.commit(QStringLiteral("edit"));
            QString again;
            ProjectStore::renameProject(renamed, QStringLiteral("Selftest Again"), &again, &err);
            a.projectMoved(renamed, again);
            const auto lost = [&] { int n = 0; for (const QString& f : a.project().referencedFiles()) n += !QFileInfo::exists(f); return n; };
            check(a.projectPath() == again && lost() == 0 && !a.project().referencedFiles().isEmpty(), "an open project that is renamed keeps its sounds");
            a.undo();
            check(lost() == 0 && a.project().tracks[0].volume != 0.33f, "after undo too");
            check(a.saveProject(a.projectPath(), &err) && !QFileInfo::exists(QFileInfo(renamed).absolutePath()), "and its old folder does not come back");
        }
        a.newProject(QStringLiteral("halfstar.house"));
        check(a.saveAsNew(QStringLiteral("Selftest Afro"), &err), "save untitled as new");

        failures += runProjectFilesSelfTest();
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
        // Stop, and a clip deleted or muted while it plays, never leave a note ringing
        {
            a.newProject(QStringLiteral("halfstar.basic"));
            Project& p = a.project();
            const int track = p.addTrack(TrackKind::Instrument, InstrumentType::Synth, QStringLiteral("Held")).id;
            const int clip = p.addNoteClip(track, 0, 4 * TICKS_PER_BAR).id;
            for (const int key : { 40, 60, 60, 72, 96 }) { Note n; n.length = 2 * TICKS_PER_BAR; n.key = key; n.start = key == 96 ? 12 : 0; p.pattern(p.clip(clip)->patternId)->notes.push_back(n); }
            p.loopEnd = 4 * TICKS_PER_BAR;
            a.notifyChanged(true);
            a.engine().prepareOffline();
            std::vector<float> buf(2 * 480);
            auto run = [&](int blocks) { float peak = 0; for (int i = 0; i < blocks; ++i) { a.engine().audioCallback(buf.data(), 480); if (i >= blocks - 20) for (float v : buf) peak = std::max(peak, std::abs(v)); } return peak; };
            a.engine().setPosition(0);
            a.engine().play();
            const float playing = run(60);
            a.engine().stop();
            check(playing > 0.01f && run(400) < 1e-3f, "stop releases every note");
            a.engine().setPosition(0);
            a.engine().play();
            run(60);
            p.clip(clip)->muted = true;
            check(run(1000) < 1e-3f, "a clip muted while it plays falls silent");
            a.engine().stop();
        }
        // Editing several clips
        {
            Project p;
            const int keys = p.addTrack(TrackKind::Instrument, InstrumentType::Synth, QStringLiteral("A")).id;
            const int other = p.addTrack(TrackKind::Instrument, InstrumentType::Synth, QStringLiteral("B")).id;
            p.addTrack(TrackKind::Audio, InstrumentType::Sampler, QStringLiteral("C"));
            const int c1 = p.addNoteClip(keys, 0, TICKS_PER_BAR).id, c2 = p.addNoteClip(other, TICKS_PER_BAR, TICKS_PER_BAR).id;
            clips::move(p, { *p.clip(c1) }, TICKS_PER_BAR, 1);
            check(p.clip(c1)->track == other && p.clip(c1)->start == TICKS_PER_BAR, "a clip moves to another track");
            check(p.clips.back().id == c1, "a moved clip goes over those it lands on");
            clips::move(p, { *p.clip(c1), *p.clip(c2) }, -9 * TICKS_PER_BAR, 1);
            check(p.clip(c1)->track == other && p.clip(c1)->start == 0 && p.clip(c2)->start == 0, "clips stop at the start and stay on tracks of their kind");
            {
                // Dragged to another track, then the first one is removed before the mouse lets go
                Project q;
                const int from = q.addTrack(TrackKind::Instrument, InstrumentType::Synth, QStringLiteral("A")).id;
                const int to = q.addTrack(TrackKind::Instrument, InstrumentType::Synth, QStringLiteral("B")).id;
                const int id = q.addNoteClip(from, 0, TICKS_PER_BAR).id;
                const std::vector<Clip> held { *q.clip(id) };
                clips::move(q, held, 0, 1);
                q.removeTrack(from);
                clips::move(q, held, TICKS_PER_BAR, 0);
                check(q.clip(id) && q.clip(id)->track == to && q.clip(id)->start == TICKS_PER_BAR, "a clip stays on a track when the one it comes from is removed");
            }
            const auto board = clips::copy(p, { c1, c2 });
            clips::remove(p, { c1, c2 });
            const auto pasted = clips::paste(p, board, 2 * TICKS_PER_BAR);
            check(p.clips.size() == 2 && pasted.size() == 2 && p.pattern(p.clips[0].patternId) && p.clips[0].start == 2 * TICKS_PER_BAR, "paste after the originals were deleted");
            Clip& f = p.clips[0];
            f.muted = true; f.transpose = -5; f.fadeIn = 24; f.color = QColor("#123456");
            Project q;
            q.fromJson(p.toJson());
            check(q.clips[0].muted && q.clips[0].transpose == -5 && q.clips[0].fadeIn == 24 && q.clips[0].color == QColor("#123456"), "clip settings are saved");
        }
        // The section shown by the Sequencer and the Piano roll
        {
            Project p;
            const int track = p.addTrack(TrackKind::Instrument, InstrumentType::Synth, QStringLiteral("Lead")).id;
            p.loopStart = 4 * TICKS_PER_BAR;
            p.loopEnd = 8 * TICKS_PER_BAR;
            // 8 bars from bar 3, repeating 3 bars: bar 5 plays the last bar of the pattern
            const int clip = p.addNoteClip(track, 2 * TICKS_PER_BAR, 3 * TICKS_PER_BAR, 3 * TICKS_PER_BAR).id;
            section::SectionClip s;
            check(section::active(p, track, 0, &s) && s.clip == clip && s.from == 0 && s.to == TICKS_PER_BAR && s.local == 2 * TICKS_PER_BAR, "a clip that began before the section");
            check(s.viewOf(2 * TICKS_PER_BAR + 24) == 24 && s.patternTickOf(24) == 2 * TICKS_PER_BAR + 24, "section ticks to pattern ticks and back");
            Note hidden; hidden.start = 0;
            check(!s.shows(hidden), "notes outside the section are not shown");
            bool created = false;
            const int second = section::clipAt(p, track, 6 * TICKS_PER_BAR, true, &created);
            check(created && p.clip(second)->start == 5 * TICKS_PER_BAR && p.clip(second)->length == 3 * TICKS_PER_BAR, "a new clip fills the empty bars only");
            check(section::clips(p, track).size() == 2 && section::active(p, track, second, &s) && s.clip == second, "the clip that was clicked is edited");
            Pattern loop;
            loop.length = TICKS_PER_BAR;
            loop.notes = { hidden };
            section::unroll(loop, 4 * TICKS_PER_BAR);
            check(loop.length == 4 * TICKS_PER_BAR && loop.notes.size() == 4 && loop.notes[3].start == 3 * TICKS_PER_BAR, "write the repeats of a pattern");
        }
        // Track list: unique names, and an order that never changes the sound
        {
            a.newProject(QStringLiteral("halfstar.basic"));
            Project& p = a.project();
            auto id = [&](const QString& name) { for (auto& t : p.tracks) if (t.name == name) return t.id; return 0; };
            check(p.uniqueTrackName(QStringLiteral("New one")) == QStringLiteral("New one"), "a free name is kept");
            const int first = p.tracks.front().id;
            const QString name = p.tracks.front().name;
            check(p.uniqueTrackName(name.toUpper()) == name.toUpper() + QStringLiteral(" 2") && p.uniqueTrackName(name, first) == name, "a taken name gets a number");
            p.addTrack(TrackKind::Bus, InstrumentType::Sampler, QStringLiteral("Bus A"));
            p.addTrack(TrackKind::Bus, InstrumentType::Sampler, QStringLiteral("Bus B"));
            const int synth = p.addTrack(TrackKind::Instrument, InstrumentType::Synth, QStringLiteral("Tone")).id;
            check(p.addTrack(TrackKind::Bus, InstrumentType::Sampler, QStringLiteral("bus b")).name == QStringLiteral("bus b 2"), "a new track never takes a used name");
            const int busA = id(QStringLiteral("Bus A")), busB = id(QStringLiteral("Bus B"));
            const int clip = p.addNoteClip(synth, 0, TICKS_PER_BAR).id;
            for (int i = 0; i < 4; ++i) { Note n; n.start = i * PPQ; n.length = PPQ / 2; n.key = 60 + i; p.pattern(p.clip(clip)->patternId)->notes.push_back(n); }
            const int kickClip = p.addNoteClip(first, 0, TICKS_PER_BAR).id;
            { Note n; n.length = PPQ; p.pattern(p.clip(kickClip)->patternId)->notes = { n }; }
            // Tone -> Bus A (ducked by the first track, quieter) -> Bus B -> master
            p.track(synth)->output = busA;
            p.track(busA)->output = busB;
            p.track(busA)->volume = 0.5f;
            p.track(busB)->volume = 0.6f;
            EffectSlot e;
            e.uid = p.newId();
            e.type = EffectType::Compressor;
            e.params = defaultValues(effectParams(e.type));
            e.params[CompP::Threshold] = -40.f;
            e.params[CompP::Sidechain] = float(p.trackNumber(first));
            p.track(busA)->effects.push_back(e);
            auto render = [&] {
                a.notifyChanged(true);
                a.engine().prepareOffline();
                a.engine().setPosition(0);
                a.engine().play();
                std::vector<float> out(2 * 48000);
                for (size_t i = 0; i < 48000; i += 480) a.engine().audioCallback(out.data() + 2 * i, 480);
                a.engine().stop();
                return out;
            };
            // Loudness, not samples: oscillators do not start at the same phase twice
            auto loudness = [](const std::vector<float>& x) {
                double sum = 0;
                for (float v : x) sum += double(v) * v;
                return 10 * std::log10(sum / double(x.size()) + 1e-12);
            };
            render();
            const double before = loudness(render());
            p.moveTrack(busB, first);
            p.moveTrack(first, 0);
            p.moveTrack(synth, busA);
            check(p.trackIndex(busB) == 0 && p.tracks.back().id == first, "tracks move in the list");
            check(int(p.track(busA)->effects[0].params[CompP::Sidechain]) == p.trackNumber(first), "a sidechain follows its track");
            render();
            const double after = loudness(render());
            fprintf(stderr, "     %.2f dB, reordered %.2f dB\n", before, after);
            check(before > -40 && std::abs(after - before) < 0.1, "reordering tracks does not change the sound");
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
        if (opt.wavPath.endsWith(".flac")) { opt.flacPath = opt.wavPath; opt.wavPath.clear(); }
        if (opt.wavPath.endsWith(".mp3")) { opt.mp3Path = opt.wavPath; opt.wavPath.clear(); }
        QString e;
        const bool ok = a.engine().exportSong(opt, nullptr, &e);
        if (!ok) fprintf(stderr, "Export failed: %s\n", qPrintable(e));
        a.engine().shutdown();
        halfstar::App::destroy();
        return ok ? 0 : 1;
    }
    QString err;
    const bool audioOk = halfstar::App::get().engine().start(&err);

    if (args.contains(QStringLiteral("--screenshot"))) app.setProperty("automation", true);
    int code;
    {
        // Qt Quick interface
        auto* studio = new halfstar::Studio(&app);
        auto* palette = new halfstar::Palette(&app);
        qmlRegisterSingletonInstance("Halfstar.Core", 1, 0, "Studio", studio);
        qmlRegisterSingletonInstance("Halfstar.Core", 1, 0, "Theme", palette);
        qmlRegisterSingletonInstance("Halfstar.Core", 1, 0, "Pointers", new halfstar::Pointers(&app));
        qmlRegisterSingletonInstance("Halfstar.Core", 1, 0, "Hints", new halfstar::Hints(&app));
        qmlRegisterSingletonInstance("Halfstar.Core", 1, 0, "Params", new halfstar::ParamBridge(&app));
        qmlRegisterSingletonInstance("Halfstar.Core", 1, 0, "Mixer", new halfstar::MixerController(&app));
        qmlRegisterSingletonInstance("Halfstar.Core", 1, 0, "Control", new halfstar::ControlController(&app));
        qmlRegisterSingletonInstance("Halfstar.Core", 1, 0, "Section", new halfstar::SectionController(&app));
        qmlRegisterSingletonInstance("Halfstar.Core", 1, 0, "Mixes", new halfstar::MixesController(&app));
        qmlRegisterSingletonInstance("Halfstar.Core", 1, 0, "Reference", new halfstar::ReferenceController(&app));
        qmlRegisterSingletonInstance("Halfstar.Core", 1, 0, "Prefs", new halfstar::SettingsController(studio));
        auto* plugins = new halfstar::PluginsController(studio);
        plugins->addDescriptorActions();
        qmlRegisterSingletonInstance("Halfstar.Core", 1, 0, "Plugins", plugins);
        auto* files = new halfstar::ProjectFilesController(&app);
        qmlRegisterSingletonInstance("Halfstar.Core", 1, 0, "ProjectFiles", files);
        auto* listen = new halfstar::SongPreview(&app);
        QObject::connect(files, &halfstar::ProjectFilesController::templatesChanged, listen, &halfstar::SongPreview::forget);
        qmlRegisterSingletonInstance("Halfstar.Core", 1, 0, "Listen", listen);
        qmlRegisterSingletonInstance("Halfstar.Core", 1, 0, "Guide", new halfstar::GuideController(studio));
        qmlRegisterSingletonInstance("Halfstar.Core", 1, 0, "Shortcuts", new halfstar::ShortcutController(&app));
        qmlRegisterSingletonInstance("Halfstar.Core", 1, 0, "Share", new halfstar::ShareController(&app));
        auto* account = new halfstar::HalfstarAccount(&app);
        if (!studio->automation()) account->refresh(false);
        qmlRegisterSingletonInstance("Halfstar.Core", 1, 0, "Account", account);
        qmlRegisterSingletonInstance("Halfstar.Core", 1, 0, "Community", new halfstar::CommunityController(&app));
        qmlRegisterType<halfstar::StyleSpec>("Halfstar.Style", 1, 0, "Style");
        auto* looks = new halfstar::LookManager(studio);
        qmlRegisterSingletonInstance("Halfstar.Core", 1, 0, "Looks", looks);
        // --look <name>: start with a style (screenshots; Qt itself uses --style)
        if (const int si = int(args.indexOf(QStringLiteral("--look"))); si > 0 && si + 1 < args.size()) looks->setStyle(args[si + 1]);
        qmlRegisterType<halfstar::KnobItem>("Halfstar.Core", 1, 0, "Knob");
        qmlRegisterType<halfstar::PluginSettings>("Halfstar.Core", 1, 0, "PluginSettings");
        qmlRegisterType<halfstar::LfoItem>("Halfstar.Core", 1, 0, "LfoGraph");
        qmlRegisterType<halfstar::TakesItem>("Halfstar.Core", 1, 0, "TakesView");
        qmlRegisterType<halfstar::FaderItem>("Halfstar.Core", 1, 0, "Fader");
        qmlRegisterType<halfstar::TrackListModel>("Halfstar.Core", 1, 0, "TrackList");
        qmlRegisterType<halfstar::SequencerView>("Halfstar.Core", 1, 0, "SequencerView");
        qmlRegisterType<halfstar::TrackLevels>("Halfstar.Core", 1, 0, "TrackLevels");
        qmlRegisterType<halfstar::SongOverview>("Halfstar.Core", 1, 0, "SongOverview");
        qmlRegisterSingletonInstance("Halfstar.Core", 1, 0, "Notes", new halfstar::NotesController(&app));
        qmlRegisterSingletonInstance("Halfstar.Core", 1, 0, "Clips", new halfstar::ClipController(&app));
        qmlRegisterType<halfstar::StepGraph>("Halfstar.Core", 1, 0, "StepGraph");
        qmlRegisterType<halfstar::ReferenceWave>("Halfstar.Core", 1, 0, "ReferenceWave");
        qmlRegisterType<halfstar::SpectrumItem>("Halfstar.Core", 1, 0, "Spectrum");
        qmlRegisterType<halfstar::EffectGraphItem>("Halfstar.Core", 1, 0, "EffectGraph");
        qmlRegisterType<halfstar::ArrangementView>("Halfstar.Core", 1, 0, "ArrangementView");
        qmlRegisterType<halfstar::PianoRollView>("Halfstar.Core", 1, 0, "PianoRollView");
        qmlRegisterType<halfstar::VelocityView>("Halfstar.Core", 1, 0, "VelocityView");
        qmlRegisterType<halfstar::InstrumentController>("Halfstar.Core", 1, 0, "InstrumentController");
        qmlRegisterType<halfstar::NoteEffectsController>("Halfstar.Core", 1, 0, "NoteEffects");
        qmlRegisterType<halfstar::PadsController>("Halfstar.Core", 1, 0, "PadsController");
        qmlRegisterType<halfstar::WaveformItem>("Halfstar.Core", 1, 0, "WaveformItem");
        qmlRegisterType<halfstar::PluginEditorItem>("Halfstar.Core", 1, 0, "PluginEditor");
        qmlRegisterType<halfstar::WaveShapeItem>("Halfstar.Core", 1, 0, "WaveShape");
        qmlRegisterType<halfstar::SongPictureItem>("Halfstar.Core", 1, 0, "SongPicture");
        qmlRegisterType<halfstar::SoundMapItem>("Halfstar.Core", 1, 0, "SoundMap");
        qmlRegisterType<halfstar::PluginBrowser>("Halfstar.Core", 1, 0, "PluginBrowser");
        qmlRegisterType<halfstar::BrowserModel>("Halfstar.Core", 1, 0, "BrowserModel");
        qmlRegisterType<halfstar::ExportController>("Halfstar.Core", 1, 0, "ExportController");
        QQmlApplicationEngine engine;
        QWK::registerTypes(&engine);
        engine.addImageProvider(QStringLiteral("icons"), new halfstar::IconProvider);
        engine.addImportPath(QStringLiteral("qrc:/"));
        engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
        if (engine.rootObjects().isEmpty()) return 1;
        auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().constFirst());
        if (window) QObject::connect(window, &QQuickWindow::frameSwapped, &halfstar::UiClock::instance(), &halfstar::UiClock::shown, Qt::QueuedConnection);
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
            // Keep the splash for a moment, even on fast machines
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
        // --add <item>: a new track, as if the item were dropped from the Browser ("preset:Wave|Moving pad")
        if (const int ai = int(args.indexOf(QStringLiteral("--add"))); ai > 0 && ai + 1 < args.size()) halfstar::dropOnTrack(0, args[ai + 1]);
        // --select <track name>: select that track (the Piano roll then shows its clip)
        int selected = 0;
        if (const int si = int(args.indexOf(QStringLiteral("--select"))); si > 0 && si + 1 < args.size()) {
            auto& a = halfstar::App::get();
            { auto g = a.project().lock(); for (auto& t : a.project().tracks) if (t.name == args[si + 1]) { selected = t.id; break; } }
            if (selected) a.selectTrack(selected);
            else if (args[si + 1] == QStringLiteral("Master")) a.selectTrack(halfstar::MASTER_ID);
        }
        // --lyrics <file.txt or .lrc>: the words of the song
        if (const int li = int(args.indexOf(QStringLiteral("--lyrics"))); li > 0 && li + 1 < args.size()) {
            auto& a = halfstar::App::get();
            QFile f(args[li + 1]);
            if (f.open(QIODevice::ReadOnly)) {
                const QString words = QString::fromUtf8(f.readAll());
                { auto g = a.project().lock(); if (!halfstar::lyrics::fromLrc(a.project(), words)) { halfstar::lyrics::setText(a.project(), words); halfstar::lyrics::placeOnSections(a.project()); } }
                a.notifyChanged(false);
            }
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
        // --effect <name>: adds an effect to the selected track; --play: plays while the picture is taken
        if (const int ei = int(args.indexOf(QStringLiteral("--effect"))); ei > 0 && ei + 1 < args.size())
            halfstar::addEffectToTrack(halfstar::App::get().selectedTrack(), QStringLiteral("effect:") + args[ei + 1]);
        if (args.contains(QStringLiteral("--play"))) halfstar::App::get().engine().play();
        if (args.contains(QStringLiteral("--launch"))) {       // the Live tab: the second scene, or the only one
            auto& p = halfstar::App::get().project();
            std::vector<std::pair<int, int>> what;
            { auto g = p.lock(); if (const auto all = halfstar::live::scenes(p); !all.empty()) for (const auto& t : p.tracks) what.push_back({ t.id, halfstar::live::clipIn(p, t.id, all[std::min<size_t>(1, all.size() - 1)]) }); }
            halfstar::App::get().engine().launch(what, 0);
        }
        // --action <plugin>: runs the first action of a plugin (opens its window), on the first clip of the selected track
        if (const int ni = int(args.indexOf(QStringLiteral("--action"))); ni > 0 && ni + 1 < args.size()) {
            int clip = 0;
            { auto g = halfstar::App::get().project().lock(); for (const auto& c : halfstar::App::get().project().clips) if (c.track == selected) { clip = c.id; break; } }
            if (clip) halfstar::App::get().selectClip(clip);
            for (const auto& action : halfstar::Extensions::get().actions) if (action.plugin == args[ni + 1]) { action.run(); break; }
        }
        if (args.contains(QStringLiteral("--home"))) emit studio->homeRequested();
        if (args.contains(QStringLiteral("--palette"))) emit studio->paletteRequested();
        if (const int di = int(args.indexOf(QStringLiteral("--dialog"))); di > 0 && di + 1 < args.size()) emit studio->dialogRequested(args[di + 1]);
        if (args.contains(QStringLiteral("--new-project"))) emit studio->newProjectRequested();
        if (shotIdx > 0 && shotIdx + 1 < args.size()) {
            const QString out = args[shotIdx + 1];
            // --size 900x560: in a window of that size
            if (const int zi = int(args.indexOf(QStringLiteral("--size"))); window && zi > 0 && zi + 1 < args.size())
                if (const QStringList wh = args[zi + 1].split(QLatin1Char('x')); wh.size() == 2) window->resize(wh[0].toInt(), wh[1].toInt());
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
            });
        }
        code = app.exec();
    }
    halfstar::App::get().engine().shutdown();
    halfstar::App::destroy();
    return code;
}
