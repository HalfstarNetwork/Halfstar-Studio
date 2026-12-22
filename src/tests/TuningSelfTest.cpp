// The tuning of the song: how high each key is, and how high every instrument really plays it
#include "EngineSelfTest.h"
#include "Scales.h"
#include "TuningBoard.h"
#include "audio/Sample.h"
#include "audio/SampleAnalysis.h"
#include "core/App.h"
#include "core/Freeze.h"
#include "core/Pads.h"
#include "core/Presets.h"
#include "ui/TrackActions.h"

#include <QFile>
#include <QJsonArray>
#include <QTemporaryDir>
#include <cmath>
#include <cstdio>

namespace halfstar {

int runTuningSelfTest() {
    int failures = 0;
    const auto check = [&](bool ok, const char* what) { fprintf(stderr, "%s %s\n", ok ? "PASS" : "FAIL", what); failures += !ok; };
    const auto near = [](double a, double b, double by) { return std::abs(a - b) <= by; };

    // Keys to pitches
    {
        Tuning t;
        check(t.usual() && t.valid() && t.offset(0) == 0 && t.offset(127) == 0, "nothing moves on a piano");
        t.a4 = 432;
        check(!t.usual() && near(t.offset(69), -0.3177, 0.0001) && t.offset(69) == t.offset(20), "an A of 432 Hz moves everything");
        t = { "Rast", { 100, 200, 300, 350, 500, 600, 700, 800, 900, 1000, 1050, 1200 }, 0, 440 };
        check(near(t.offset(64), -0.5, 1e-6) && near(t.offset(52), -0.5, 1e-6) && near(t.offset(76), -0.5, 1e-6) && t.offset(60) == 0 && t.offset(62) == 0 && t.offset(48) == 0, "a quarter tone lower, in every octave");
        t.root = 7;
        check(near(t.offset(59), -0.5, 1e-6) && t.offset(64) == 0 && t.offset(55) == 0, "from another first note");
        t = { "Nineteen", {}, 9, 440 };
        for (int i = 1; i <= 19; ++i) t.steps.push_back(1200.0 * i / 19);
        const auto pitch = [&](int key) { return key + t.offset(key); };
        check(near(pitch(57), 57, 1e-5) && near(pitch(76), 69, 1e-5) && near(pitch(38), 45, 1e-5) && near(pitch(58) - pitch(57), 12.0 / 19, 1e-5) && near(pitch(37) - pitch(36), 12.0 / 19, 1e-5), "nineteen keys for an octave, up and down");
        bool rises = true, valid = true;
        for (const auto& k : scales::known()) {
            valid &= k.tuning.valid();
            for (int r = 0; r < 12; ++r) { Tuning x = k.tuning; x.root = r; for (int key = 1; key < 128; ++key) rises &= key + x.offset(key) > key - 1 + x.offset(key - 1); }
        }
        check(valid && rises, "every tuning rises from key to key");
        check(tuningFromJson(tuningToJson(t)) == t, "saved and read");
        QJsonObject bad = tuningToJson(t);
        bad["root"] = 40;
        check(tuningFromJson(bad).usual() && tuningFromJson({ { "steps", QJsonArray { 1200, 0 } } }).usual() && tuningFromJson({ { "a4", 1e9 } }).usual(), "what is damaged is left out");
    }
    // Scala files
    {
        Tuning t;
        QString error;
        check(readScala("! test.scl\n!\nJust something\n 5\n!\n 9/8 a comment\n 386.314\n 3/2\n 5/3 \n 2\n", &t, &error) && t.name == "Just something" && t.steps.size() == 5 && near(t.steps[0], 203.91, 0.01) && near(t.steps[1], 386.314, 1e-6) && near(t.steps[4], 1200, 1e-6), "a Scala file: ratios, cents and comments");
        check(readScala("windows\r\n2\r\n600.0\r\n2/1\r\n", &t, &error) && t.steps.size() == 2, "from Windows");
        bool refused = true;
        for (const char* text : { "", "a\n", "a\nb\n", "a\n0\n", "a\n500\n", "a\n3\n100.0\n", "a\n1\n1/0\n", "a\n1\n-3/2\n", "a\n2\n100.0\n0.0\n", "a\n1\nnan.\n", "a\n1\n1/2/3\n" }) { error.clear(); refused &= !readScala(text, &t, &error) && !error.isEmpty(); }
        check(refused && t.steps.size() == 2, "other files are refused, and why is said");
    }

    // What is really played, by every instrument
    auto& a = App::get();
    Project& p = a.project();
    a.newProject(QStringLiteral("halfstar.basic"));
    QTemporaryDir dir;
    const QString tone = dir.filePath(QStringLiteral("Tone.wav"));
    {
        std::vector<float> wave(96000);
        for (size_t i = 0; i < wave.size(); ++i) for (int h = 1; h < 5; ++h) wave[i] += 0.2f / float(h) * std::sin(6.2831853f * std::fmod(261.62557f * float(h) * float(i) / 48000, 1.f));
        SampleCache::writeWav(tone, wave.data(), wave.data(), int(wave.size()), 48000, 24, nullptr);
    }
    const auto heard = [&](InstrumentType type, const QString& name, int key, const Tuning& tuning, float fine = 0) {
        int track;
        {
            auto g = p.lock();
            p.clear();
            p.bpm = 120;
            p.tuning = tuning;
            Track& t = p.addTrack(TrackKind::Instrument, type, name);
            t.params = defaultValues(instrumentParams(type));
            if (type == InstrumentType::Sampler) t.samplePath = tone;
            // Only the note: nothing that moves its pitch, or that is not in tune by nature
            const auto& infos = instrumentParams(type);
            for (size_t i = 0; i < infos.size(); ++i)
                for (const char* moving : { "Vibrato", "Detune", "Wow", "Leakage", "Scatter", "Octaves", "Unison", "Spray", "Drift", "Tremolo", "Chorus" })
                    if (infos[i].name.contains(QLatin1String(moving), Qt::CaseInsensitive)) t.params[i] = infos[i].min;
            track = t.id;
            Note n; n.key = key; n.length = 2 * TICKS_PER_BAR; n.velocity = 0.8f; n.fine = fine;
            p.pattern(p.addNoteClip(track, 0, 2 * TICKS_PER_BAR, 2 * TICKS_PER_BAR).patternId)->notes = { n };
            ++p.structureVersion;
        }
        a.notifyChanged(true);
        Sample s;
        AudioEngine::ExportOptions o;
        o.track = track;
        o.trackL = &s.left;
        o.trackR = &s.right;
        o.tailSeconds = 0;
        a.engine().exportSong(o, {}, nullptr);
        s.sampleRate = a.engine().sampleRate();
        s.right = s.left;
        return analysis::note(s);
    };
    Tuning quarter { "Quarter", { 100, 200, 300, 350, 500, 600, 700, 800, 900, 1000, 1050, 1200 }, 0, 440 };
    const auto lower = [&](InstrumentType type, const QString& name, int key) {
        const double usual = heard(type, name, key, {}), low = heard(type, name, key, quarter);
        const bool ok = usual > 0 && near(usual - low, 0.5, 0.06);
        if (!ok) fprintf(stderr, "     %s: %.2f, then %.2f\n", qPrintable(name), usual, low);
        return ok;
    };
    bool all = lower(InstrumentType::Sampler, QStringLiteral("Tone"), 64);
    for (const char* name : { "Synth", "808", "FM", "Acoustic", "Macro", "Wave", "Keys", "Organ", "Guitar" }) {
        const InstrumentType type = instrumentForFeature(QStringLiteral("instrument:") + QLatin1String(name));
        all &= lower(type, QStringLiteral("My %1").arg(QLatin1String(name)), QLatin1String(name) == QLatin1String("808") ? 40 : 64);
    }
    check(all, "every instrument plays the quarter tone");
    check(near(heard(InstrumentType::Sampler, QStringLiteral("Kick"), 64, quarter), 64, 0.06), "drums stay as they are");
    check(near(heard(InstrumentType::Sampler, QStringLiteral("Tone"), 64, quarter, 20), 63.7, 0.06), "on top of the tuning of a note");
    {
        // Frozen: another tuning is another sound
        heard(InstrumentType::Sampler, QStringLiteral("Tone"), 64, {});
        const int track = p.tracks[0].id;
        const QString before = freeze::fingerprint(p, track);
        { auto g = p.lock(); p.tuning = quarter; }
        check(freeze::fingerprint(p, track) != before, "a frozen track is made again");
        Project other;
        check(other.fromJson(p.toJson()) && other.tuning == quarter, "a part of the project");
        { auto g = p.lock(); p.tuning = {}; }
        check(!p.toJson().contains(QStringLiteral("tuning")) && freeze::fingerprint(p, track) == before, "that takes no room when it is the usual one");
    }
    // The window
    {
        a.commit(QStringLiteral("test"));
        const int steps = int(a.history().size());
        TuningBoard b;
        b.start();
        check(b.current() == 0 && b.notes().size() == 13 && b.names().size() == int(scales::known().size()), "a piano to begin with");
        b.choose(2);
        check(p.tuning.name == "Bayati" && b.root() == 2 && b.notes()[2].toMap()["cents"] == -50 && b.notes()[0].toMap()["name"].toString().startsWith("D"), "Bayati, on D");
        check(int(a.history().size()) == steps + 1, "a step of the history");
        b.setA4(432.04, true);
        b.choose(1);
        check(p.tuning.a4 == 432 && p.tuning.name == "Rast", "the A stays with another tuning");
        QFile f(dir.filePath(QStringLiteral("five.scl")));
        check(f.open(QIODevice::WriteOnly) && f.write("Five\n2\n700.\n2/1\n") > 0, "a file");
        f.close();
        check(b.load(f.fileName()) && b.current() == int(scales::known().size()) && b.names().last() == "Five" && b.notes().size() == 3, "a Scala file is one more in the list");
        check(!b.load(tone) && p.tuning.name == "Five", "another file changes nothing");
        a.undo();
        check(b.current() != int(scales::known().size()), "the window follows an undo");
    }
    { auto g = p.lock(); p.clear(); }
    a.notifyChanged(true);
    return failures;
}

} // namespace halfstar
