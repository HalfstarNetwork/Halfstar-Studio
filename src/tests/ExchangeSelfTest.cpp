// Projects of other studios: what is written is read again, and damaged files are refused
#include "ExchangeSelfTest.h"
#include "Als.h"
#include "Flp.h"
#include "core/App.h"
#include "core/Exchange.h"
#include "core/Warp.h"
#include "core/PluginManager.h"

#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <cmath>
#include <cstdio>
#include <set>

namespace halfstar {

static void show(const Project& p, const QStringList& notes) {
    fprintf(stderr, "  \"%s\" %.3f BPM, %s, %d ticks, %d patterns\n", qPrintable(p.title), p.bpm, qPrintable(p.meter.name()), p.songLengthTicks(), int(p.patterns.size()));
    for (const Track& t : p.tracks) {
        int clips = 0, played = 0;
        std::set<int> patterns;
        for (const Clip& c : p.clips) if (c.track == t.id) { ++clips; if (const Pattern* x = p.pattern(c.patternId)) { patterns.insert(x->id); played += int(x->notes.size()); } }
        fprintf(stderr, "  %-10s %-22s vol %.2f pan %+.2f %s %3d clips, %d patterns, %d notes  %s\n",
                t.kind == TrackKind::Bus ? "bus" : t.kind == TrackKind::Audio ? "audio" : qPrintable(instrumentName(t.type)), qPrintable(t.name), double(t.volume), double(t.pan),
                t.muted ? "muted" : "", clips, int(patterns.size()), played, qPrintable(QFileInfo(t.samplePath).fileName()));
    }
    for (const QString& n : notes) fprintf(stderr, "  * %s\n", qPrintable(n));
}

int runExchangeSelfTest(const QStringList& files) {
    int failures = 0;
    const auto check = [&](bool ok, const char* what) { fprintf(stderr, "%s %s\n", ok ? "PASS" : "FAIL", what); failures += !ok; };
    auto& a = App::get();
    a.engine().prepareOffline(48000);
    const QList<ProjectFormat> formats {
        { "flp", {}, {}, "flp", flp::read, flp::write },
        { "als", {}, {}, "als", als::read, als::write },
    };
    for (const QString& path : files) {
        for (const auto& f : formats) {
            if (QFileInfo(path).suffix() != f.extension) continue;
            QStringList notes;
            QString error;
            const bool ok = exchange::open(f, path, &notes, &error);
            fprintf(stderr, "%s %s\n", qPrintable(QFileInfo(path).fileName()), ok ? "" : qPrintable(error));
            check(ok, "a real project is opened");
            if (!ok) continue;
            show(a.project(), notes);
            a.project().save(path + QStringLiteral(".hstudio"));
        }
    }
    if (!files.isEmpty()) return failures;

    for (const char* name : { "HalfstarFlp", "HalfstarAls" }) {
        const auto* d = PluginManager::instance().find(QString::fromLatin1(name));
        check(d && !d->enabledByDefault, "the plugin is there, and turned off until it is wanted");
        const auto& known = Extensions::get().projectFormats;
        const bool added = std::any_of(known.begin(), known.end(), [&](const ProjectFormat& f) { return d && d->provides.contains(QStringLiteral("format:") + f.id); });
        check(d && d->enabled == added, "it adds its format only when it is turned on");
    }

    // ---- A song goes out and comes back ----
    QTemporaryDir dir;
    const auto play = [&](const QString& name) {
        AudioEngine::ExportOptions opt;
        opt.wavPath = dir.filePath(name);
        opt.bits = 32;
        QString error;
        std::vector<float> none;
        if (!a.engine().exportSong(opt, nullptr, &error)) return none;
        const SamplePtr sound = SampleCache::decodeFile(opt.wavPath, 48000);
        return sound ? sound->left : none;
    };
    for (const auto& f : formats) {
        const bool als = f.id == QLatin1String("als");
        a.newProject(QStringLiteral("halfstar.basic"));
        std::vector<Note> melody;
        {
            auto g = a.project().lock();
            Project& p = a.project();
            p.clear();
            p.title = QStringLiteral("Été & <co>");
            p.bpm = 97.5;
            p.meter = { 3, 4 };
            if (als) p.tempos = { { 576, 120, true }, { 864, 90, false } };
            p.markers = { { 0, QStringLiteral("Intro") }, { 576, QStringLiteral("Refrain \"1\"") } };
            const int bar = p.meter.barTicks();
            Track& keys = p.addTrack(TrackKind::Instrument, InstrumentType::Synth, QStringLiteral("Clés & piano"));
            keys.volume = 0.5f;
            keys.pan = 0.4f;
            for (int i = 0; i < 9; ++i) { Note n; n.start = i * 32; n.length = 24; n.key = 60 + i; n.velocity = 0.25f + 0.0625f * float(i); melody.push_back(n); }
            const int pattern = exchange::addPattern(p, melody, bar);
            exchange::addClip(p, keys.id, pattern, 0, bar);
            exchange::addClip(p, keys.id, pattern, 2 * bar, bar).name = QStringLiteral("Again");
            // A tick of the clock on each beat, as a sound
            std::vector<float> x(48000, 0.f);
            for (int i = 0; i < 400; ++i) x[size_t(i)] = 0.5f * float(std::sin(i * 0.3)) * float(400 - i) / 400;
            SampleCache::writeWav(dir.filePath(QStringLiteral("tick.wav")), x.data(), x.data(), int(x.size()), 48000, 32);
            const int hits = p.addTrack(TrackKind::Audio, InstrumentType::Sampler, QStringLiteral("Hits")).id;
            for (int i = 0; i < 9; ++i) {
                Clip c;
                c.id = p.newId(); c.type = ClipType::Audio; c.track = hits; c.start = 96 * i + 480; c.length = 48;
                c.audioPath = dir.filePath(QStringLiteral("tick.wav")); c.tempoSync = false;
                p.clips.push_back(c);
            }
        }
        a.notifyChanged(true);
        const std::vector<float> before = play(QStringLiteral("before.wav"));
        const QString path = dir.filePath(QStringLiteral("Été.") + f.extension);
        QStringList notes;
        QString error;
        if (qEnvironmentVariableIsSet("EXCHANGE_KEEP")) { exchange::save(f, qEnvironmentVariable("EXCHANGE_KEEP") + QStringLiteral("/song.") + f.extension, nullptr, &notes, &error); notes.clear(); }  // to look at it
        check(exchange::save(f, path, nullptr, &notes, &error) && !notes.isEmpty(), "a song is written for another studio");
        notes.clear();
        const bool opened = exchange::open(f, path, &notes, &error);
        if (!opened) fprintf(stderr, "  %s\n", qPrintable(error));
        check(opened && a.projectPath().isEmpty() && a.isModified(), "it is opened again, as a new song");
        if (!opened) continue;
        show(a.project(), notes);
        {
            auto g = a.project().lock();
            const Project& p = a.project();
            check(p.title == (als ? QStringLiteral("Été") : QStringLiteral("Été & <co>")) && std::abs(p.bpm - 97.5) < 1e-3 && p.meter == TimeSignature { 3, 4 }, "with its tempo and its time signature");
            const Track* keys = nullptr;
            const Track* hits = nullptr;
            for (const Track& t : p.tracks) { if (t.name == QStringLiteral("Clés & piano")) keys = &t; if (t.name == QStringLiteral("Hits")) hits = &t; }
            bool same = keys && keys->muted;
            int played = 0;
            for (const Clip& c : p.clips) {
                if (!keys || c.track != keys->id) continue;
                const Pattern* x = p.pattern(c.patternId);
                same &= x && x->notes.size() == melody.size() && c.start == played * 576 && c.length == 288;
                for (size_t i = 0; same && i < melody.size(); ++i)
                    same &= x->notes[i].start == melody[i].start && x->notes[i].length == melody[i].length && x->notes[i].key == melody[i].key && std::abs(x->notes[i].velocity - melody[i].velocity) < 0.01f;
                ++played;
            }
            check(same && played == 2, "with its notes, at their places");
            int sounds = 0;
            for (const Clip& c : p.clips) sounds += hits && c.track == hits->id && QFileInfo(c.audioPath).isFile();
            for (const Clip& c : p.clips) {
                if (c.type != ClipType::Audio || !c.tempoSync) continue;
                // A recording of the song is in time with it, at every moment
                const TempoMap map = p.tempoMap();
                double most = 0;
                for (int at = 0; at <= c.length; at += 12) most = std::max(most, std::abs(map.secondsBetween(c.start - c.offset, c.start + at) - warp::secondsAt(c, c.offset + at)));
                if (most > 0.001) fprintf(stderr, "     a clip at %d is %.3f ms away\n", c.start, most * 1000);
                sounds -= most > 0.001 ? 100 : 0;
            }
            check(sounds == 1, "with its sounds, in time everywhere");
            if (als) check(p.markers.size() == 2 && p.markers[1].tick == 576 && p.markers[1].name == QStringLiteral("Refrain \"1\""), "with the names of its parts");
            if (als) check(p.tempos.size() == 2 && p.tempos[0] == TempoPoint { 576, 120, true } && p.tempos[1] == TempoPoint { 864, 90, false }, "with its changes of tempo");
        }
        // Heard as before
        const std::vector<float> after = play(QStringLiteral("after.wav"));
        double xy = 0, xx = 0, yy = 0;
        for (size_t i = 0; i < std::min(before.size(), after.size()); ++i) { xy += double(before[i]) * after[i]; xx += double(before[i]) * before[i]; yy += double(after[i]) * after[i]; }
        const double alike = xx > 0 && yy > 0 ? xy / std::sqrt(xx * yy) : 0;
        fprintf(stderr, "     alike: %.6f, level x%.3f\n", alike, xx > 0 ? std::sqrt(yy / xx) : 0.0);
        check(alike > 0.999 && std::abs(std::sqrt(yy / xx) - 1) < 0.01, "it sounds the same");

        // Damaged files are refused, and never harm
        QFile file(path);
        check(file.open(QIODevice::ReadOnly), "the file is there");
        const QByteArray whole = file.readAll();
        unsigned seed = 7;
        const auto draw = [&](qsizetype n) { seed = seed * 1664525u + 1013904223u; return qsizetype(seed >> 8) % std::max<qsizetype>(1, n); };
        int refused = 0;
        for (int i = 0; i < 150; ++i) {
            QByteArray bad = whole;
            if (i % 3 == 0) bad.truncate(draw(whole.size()));
            else for (int k = 0; k < 1 + i % 7; ++k) bad[draw(bad.size())] = char(draw(256));
            const QString broken = dir.filePath(QStringLiteral("broken.") + f.extension);
            QFile out(broken);
            if (out.open(QIODevice::WriteOnly)) { out.write(bad); out.close(); }
            Project p;
            p.clear();
            refused += !f.read(broken, p, &notes, &error);
        }
        fprintf(stderr, "     %d of 150 damaged files refused\n", refused);
        check(refused > 0, "damaged files are refused or read as well as possible");
    }
    check(!exchange::similarSound(QStringLiteral("Kick Basic")).isEmpty() && exchange::similarSound(QStringLiteral("My voice")).isEmpty(), "a drum that is missing has a similar one");
    fprintf(stderr, failures ? "SELFTEST FAILED\n" : "SELFTEST OK\n");
    return failures;
}

} // namespace halfstar
