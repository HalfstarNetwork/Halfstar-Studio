// Projects of other studios: what is written is read again, and damaged files are refused
#include "ExchangeSelfTest.h"
#include "Als.h"
#include "Flp.h"
#include "MidiFile.h"
#include "MusicXml.h"
#include "core/Arranging.h"
#include "core/App.h"
#include "core/Exchange.h"
#include "core/Warp.h"
#include "core/Pads.h"
#include "core/PluginManager.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <cmath>
#include <cstdio>
#include <random>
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

// Songs at random, written and read again: the same notes, in each format
static QString comesBack(const QString& format, const QString& folder, unsigned seed) {
    std::mt19937 rng(seed);
    const auto pick = [&](int n) { return int(rng() % unsigned(n)); };
    // A score has only the lengths that can be written, and one strength for a chord
    const bool score = format == QLatin1String("musicxml");
    const TimeSignature meters[] = { { 4, 4 }, { 3, 4 }, { 6, 8 }, { 5, 4 }, { 7, 8 } };
    exchange::Song song;
    song.title = QStringLiteral("Été 夏 & <b>");
    song.meter = meters[pick(5)];
    song.bpm = 60 + pick(120);
    const int bar = song.meter.barTicks(), bars = 1 + pick(6);
    song.length = bar * bars;
    const QStringList names { QStringLiteral("Clés"), QStringLiteral("ギター"), QStringLiteral("Бас \"2\""), QStringLiteral("a & b <c>") };
    for (int t = 0; t < 1 + pick(4); ++t) {
        exchange::Line line;
        line.name = names[t];
        line.instrument = true;
        exchange::Part part { 0, song.length, {}, {} };
        const int unit = score ? 24 : 1;
        if (score)          // a melody with chords and silences: more voices at once are written in a simpler way
            for (int at = 0; at < song.length;) {
                const int left = song.length - at, length = std::min(left, (1 + pick(8)) * unit), key = 40 + pick(30);
                if (pick(5)) for (int k = 0; k < 1 + pick(3); ++k) { Note n; n.start = at; n.length = length; n.key = key + 4 * k; n.velocity = float(1 + pick(127)) / 127.f; part.notes.push_back(n); }
                at += length;
            }
        if (score && part.notes.empty()) { Note n; n.length = 96; part.notes.push_back(n); }
        for (int k = 0; !score && k < 1 + pick(40); ++k) {
            Note n;
            n.start = pick(song.length / unit) * unit;
            n.length = std::min((1 + pick(200)) * unit, song.length - n.start);
            n.key = 36 + pick(48);
            n.velocity = float(1 + pick(127)) / 127.f;
            // The same key does not sound twice at once
            if (std::any_of(part.notes.begin(), part.notes.end(), [&](const Note& o) { return o.key == n.key && o.start < n.start + n.length && n.start < o.start + o.length; })) continue;
            part.notes.push_back(n);
        }
        std::sort(part.notes.begin(), part.notes.end(), [](const Note& x, const Note& y) { return x.start != y.start ? x.start < y.start : x.key < y.key; });
        line.parts.push_back(part);
        song.lines.push_back(line);
    }
    const QString path = QDir(folder).filePath(QStringLiteral("random.") + format);
    QString error;
    QStringList said;
    std::vector<NoteTrack> back;
    double bpm = 0;
    TimeSignature meter { 0, 0 };
    bool ok = false;
    if (format == QLatin1String("mid")) {
        std::vector<midi::Track> out, in;
        for (const auto& l : song.lines) out.push_back({ l.name, l.parts[0].notes });
        midi::Time time;
        ok = midi::write(path, out, { song.bpm, {}, song.meter }, &error) && midi::read(path, in, &time, &error);
        for (const auto& t : in) back.push_back({ t.name, t.notes });
        bpm = time.bpm;
        meter = time.meter;
    } else if (score) {
        std::vector<NoteTrack> out;
        for (const auto& l : song.lines) out.push_back({ l.name, l.parts[0].notes });
        ok = score::writeXml(path, score::fromNotes(out, song.bpm, song.meter), song.title, {}, &error) && score::readXml(path, back, &bpm, &error, &meter);
    } else {
        Project p;
        p.clear();
        ok = (format == QLatin1String("als") ? als::write(path, song, &said, &error) && als::read(path, p, &said, &error) : flp::write(path, song, &said, &error) && flp::read(path, p, &said, &error));
        bpm = p.bpm;
        meter = p.meter;
        for (const Track& t : p.tracks) if (t.isInstrument()) back.push_back({ t.name, arranging::songNotes(p, t.id) });
    }
    if (!ok) return QStringLiteral("cannot be read again: %1").arg(error);
    if (std::abs(bpm - song.bpm) > 0.01 || !(meter == song.meter)) return QStringLiteral("%1 BPM in %2 instead of %3 in %4").arg(bpm).arg(meter.name()).arg(song.bpm).arg(song.meter.name());
    if (back.size() != song.lines.size()) return QStringLiteral("%1 tracks instead of %2").arg(back.size()).arg(song.lines.size());
    for (size_t t = 0; t < back.size(); ++t) {
        auto& got = back[t].notes;
        const auto& want = song.lines[t].parts[0].notes;
        // (.flp: the letters of western Europe only)
        if (back[t].name != song.lines[t].name && !(format == QLatin1String("flp") && back[t].name.contains(QLatin1Char('_')))) return QStringLiteral("a track is called %1 instead of %2").arg(back[t].name, song.lines[t].name);
        std::sort(got.begin(), got.end(), [](const Note& x, const Note& y) { return x.start != y.start ? x.start < y.start : x.key < y.key; });
        if (got.size() != want.size()) return QStringLiteral("%1 notes instead of %2").arg(got.size()).arg(want.size());
        for (size_t i = 0; i < got.size(); ++i) {
            const Note &x = got[i], &y = want[i];
            if (x.start != y.start || x.length != y.length || x.key != y.key || (!score && std::abs(x.velocity - y.velocity) > 0.0045f))
                return QStringLiteral("a note at %1, %2 long, key %3, strength %4 instead of %5, %6, %7, %8").arg(x.start).arg(x.length).arg(x.key).arg(x.velocity).arg(y.start).arg(y.length).arg(y.key).arg(y.velocity);
        }
    }
    return {};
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
    // A file from elsewhere: drums on their pads, instruments that resemble those it asks for, an accent of
    // Japan in a name, and a last note that nothing ends
    {
        const auto chunk = [](const char* id, const QByteArray& d) { QByteArray b(id, 4); for (int i = 3; i >= 0; --i) b += char(d.size() >> (8 * i) & 0xff); return b + d; };
        const QByteArray end("\x00\xff\x2f\x00", 4);
        const QByteArray name = QStringLiteral("ピアノ").toUtf8();
        QByteArray keys("\x00\xff\x03", 3);
        keys += char(name.size());
        keys += name + QByteArray("\x00\xc0\x20\x00\x90\x3c\x64\x60\x80\x3c\x40\x00\x90\x40\x64\x81\x40\xff\x2f\x00", 20);
        const QByteArray drums = QByteArray("\x00\x99\x23\x64\x18\x89\x23\x40\x00\x99\x39\x64\x18\x89\x39\x40", 16) + end;
        QFile f(dir.filePath(QStringLiteral("elsewhere.mid")));
        if (f.open(QIODevice::WriteOnly)) { f.write(chunk("MThd", QByteArray("\x00\x01\x00\x02\x00\x60", 6)) + chunk("MTrk", keys) + chunk("MTrk", drums)); f.close(); }
        std::vector<midi::Track> tracks;
        midi::Time time;
        QString error;
        Project p;
        p.clear();
        const bool read = midi::read(f.fileName(), tracks, &time, &error) && tracks.size() == 2;
        check(read && tracks[0].name == QStringLiteral("ピアノ") && tracks[0].notes.size() == 2 && tracks[0].notes[1].length == 192 && tracks[0].program == 32 && tracks[1].drums, "a MIDI file from elsewhere is read whole");
        if (read) midi::toProject(p, tracks, time, QStringLiteral("Song"));
        const auto hits = p.tracks.size() == 2 ? arranging::songNotes(p, p.tracks[1].id) : std::vector<Note>();
        check(hits.size() == 2 && pads::is(p.tracks[1]) && !pads::path(p.tracks[1], 0).isEmpty() && hits[0].key == 36 && hits[1].key == 49, "its drums are played by pads");
        check(p.tracks.size() == 2 && (p.tracks[0].type != InstrumentType::Synth || p.tracks[0].params != defaultValues(instrumentParams(InstrumentType::Synth))), "its bass by a bass");
    }
    for (const char* format : { "mid", "als", "flp", "musicxml" }) {
        int wrong = 0;
        QString first;
        for (unsigned seed = 1; seed <= 150; ++seed)
            if (const QString what = comesBack(QLatin1String(format), dir.path(), seed); !what.isEmpty()) { ++wrong; if (first.isEmpty()) first = QStringLiteral(" (%1): %2").arg(seed).arg(what); }
        check(!wrong, qPrintable(QStringLiteral("songs at random come back as they were from .%1, %2 of 150 did not%3").arg(QLatin1String(format)).arg(wrong).arg(first)));
    }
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
