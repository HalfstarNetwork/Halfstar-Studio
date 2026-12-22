#include "DamageSelfTest.h"
#include "Als.h"
#include "Flp.h"
#include "MidiFile.h"
#include "MusicXml.h"
#include "SamplingSelfTest.h"
#include "audio/Sample.h"
#include "audio/SoundBankInstrument.h"
#include "core/App.h"
#include "core/Chains.h"
#include "core/Exchange.h"
#include "core/Extensions.h"
#include "core/SongPicture.h"
#include "net/Archive.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <miniz.h>

#include <cmath>
#include <cstdio>
#include <functional>
#include <random>

namespace halfstar {

namespace {

constexpr int RATE = 48000;

// A gzip file without a name, as written by the exchange plugin
QByteArray unzipped(const QByteArray& d) {
    size_t size = 0;
    void* out = tinfl_decompress_mem_to_heap(d.constData() + 10, size_t(d.size() - 18), &size, 0);
    const QByteArray r(static_cast<const char*>(out), out ? qsizetype(size) : 0);
    mz_free(out);
    return r;
}

struct Damage {
    std::mt19937 rng;
    int draw(qsizetype n) { return n <= 1 ? 0 : int(rng() % quint32(n)); }
    template <class T> T one(std::initializer_list<T> l) { return *(l.begin() + draw(qsizetype(l.size()))); }

    // Bytes changed, taken away, repeated; sizes and counts that say anything
    QByteArray bytes(QByteArray d) {
        for (int k = 1 + draw(6); k > 0 && !d.isEmpty(); --k) {
            // Most of what matters is at the beginning of a file
            const int at = draw(draw(2) ? d.size() : std::min<qsizetype>(d.size(), 512)), n = 1 + draw(std::min<qsizetype>(64, d.size() - at));
            switch (draw(7)) {
            case 0: d.truncate(at); break;
            case 1: d.remove(at, n); break;
            case 2: d.insert(at, d.mid(at, n)); break;
            case 3: d[at] = char(d[at] ^ (1 << draw(8))); break;
            case 4: d[at] = char(draw(256)); break;
            default: {
                const quint32 v = one<quint32>({ 0u, 1u, 0x7fu, 0xffu, 0x7fffu, 0x8000u, 0xffffu, 0x7fffffffu, 0x80000000u, 0xffffffffu, 0xfffffff0u });
                const bool big = draw(2);
                const int size = one({ 1, 2, 4 });
                for (int i = 0; i < size && at + i < d.size(); ++i) d[at + i] = char(v >> 8 * (big ? size - 1 - i : i));
            } }
        }
        return d;
    }
    // Numbers and words of a text replaced by others
    QByteArray text(QByteArray d) {
        for (int k = 1 + draw(5); k > 0 && !d.isEmpty(); --k) {
            qsizetype at = draw(d.size());
            while (at < d.size() && !(d[at] >= '0' && d[at] <= '9')) ++at;
            qsizetype end = at;
            while (end < d.size() && ((d[end] >= '0' && d[end] <= '9') || d[end] == '.')) ++end;
            if (at < end) d.replace(at, end - at, one<const char*>({ "0", "-1", "1", "127", "128", "-2147483648", "2147483647", "4294967296", "1e300", "-1e300", "1e-300", "nan", "inf", "", "0.0000001", "99999" }));
        }
        return draw(6) ? d : bytes(d);
    }
    // A value somewhere in a project becomes another, of another kind
    QJsonValue json(const QJsonValue& v, int depth = 0) {
        if (depth > 1 && !draw(4)) return replaced(v);
        if (v.isObject()) {
            QJsonObject o = v.toObject();
            if (o.isEmpty()) return replaced(v);
            const QString key = o.keys().at(draw(o.size()));
            if (!draw(12)) o.remove(key); else o[key] = json(o[key], depth + 1);
            return o;
        }
        if (v.isArray()) {
            QJsonArray a = v.toArray();
            if (a.isEmpty()) return replaced(v);
            const int i = draw(a.size());
            switch (draw(10)) {
            case 0: a.removeAt(i); break;
            case 1: { const QJsonValue again = a.at(i); a.append(again); break; }
            default: a[i] = json(a.at(i), depth + 1);
            }
            return a;
        }
        return replaced(v);
    }
    QJsonValue replaced(const QJsonValue& v) {
        if (v.isString() && draw(3)) return QStringLiteral("%1").arg(one<const char*>({ "", "tr/1/vol", "fx/-1/0", "lfo/99999/0", "master", "../../x", "#zzzzzz", "\n" }));
        switch (draw(5)) {
        case 0: return QJsonValue();
        case 1: return QJsonArray();
        case 2: return QJsonObject();
        default: return one<double>({ 0, 1, -1, 2, 127, 128, -2147483648.0, 2147483647.0, 4294967296.0, 1e15, 1e300, -1e300, 1e-300, 0.5, 100000 });
        }
    }
};

struct Bench {
    App& app = App::get();
    AudioEngine& engine = app.engine();
    QTemporaryDir dir;
    Damage damage;
    int count = 0, failures = 0;

    void check(bool ok, const QString& what) {
        fprintf(stderr, "%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
        failures += !ok;
    }
    static QString kept(const char* extension) { return QDir::temp().filePath(QStringLiteral("halfstar-damaged.") + QString::fromLatin1(extension)); }
    static QByteArray contents(const QString& path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); }

    // `use` reads the file and says whether what it gives is sound
    void run(const char* what, const char* extension, const std::function<QByteArray()>& next, const std::function<bool(const QString&)>& use) {
        const QString path = kept(extension);
        qint64 slowest = 0;
        for (int i = 0; i < count; ++i) {
            { QFile f(path); if (!f.open(QIODevice::WriteOnly) || f.write(next()) < 0) { check(false, QStringLiteral("a file is written")); return; } }
            QElapsedTimer t;
            t.start();
            const bool sound = use(path);
            slowest = std::max(slowest, t.elapsed());
            if (!sound || t.elapsed() > 8000) {
                const QString aside = kept((QByteArray(extension) + ".kept").constData());
                QFile::remove(aside);
                QFile::copy(path, aside);
                check(false, QStringLiteral("%1: number %2, %3 ms, see %4").arg(QString::fromLatin1(what)).arg(i).arg(t.elapsed()).arg(aside));
                return;
            }
        }
        check(true, QStringLiteral("%1: %2 damaged files, %3 ms at most").arg(QString::fromLatin1(what)).arg(count).arg(slowest));
        QFile::remove(path);
    }

    // Everything that happens to a song that was opened
    bool live(Project& read) {
        SongPicture::of(read);
        {
            const QJsonObject once = read.toJson();
            Project again;
            if (!again.fromJson(once)) return false;
            again.songLengthTicks();
        }
        {
            const auto g = app.project().lock();
            app.project().fromJson(read.toJson());
        }
        app.notifyChanged(true);
        engine.prepareOffline(RATE);
        std::vector<float> buf(2 * 480);
        const int end = std::max(1, app.project().songLengthTicks());
        for (const double at : { 0.0, double(app.project().loopStart), double(end) * damage.draw(1000) / 1000 }) {
            engine.setPosition(at);
            engine.play();
            for (int i = 0; i < 12; ++i) engine.audioCallback(buf.data(), 480);
            engine.stop();
            for (const float x : buf) if (!std::isfinite(x)) return false;
        }
        return true;
    }
    bool usable(const Project& p) const {
        for (const Clip& c : p.clips) if (c.length < 1 || c.start < 0) return false;
        for (const Pattern& x : p.patterns) for (const Note& n : x.notes) if (n.key < 0 || n.key > 127 || n.length < 1 || !std::isfinite(n.velocity)) return false;
        return std::isfinite(p.bpm) && p.bpm > 0;
    }
};

// A song with something of everything
void compose(Bench& b, const QString& sound) {
    b.app.newProject(QStringLiteral("halfstar.basic"));
    Project& p = b.app.project();
    const auto g = p.lock();
    const int bar = p.meter.barTicks();
    Track& keys = p.addTrack(TrackKind::Instrument, InstrumentType::Synth, QStringLiteral("Keys"));
    const int k = keys.id;
    for (int type = 0; type < int(EffectType::Count); ++type) {
        if (EffectType(type) == EffectType::Vst3 || effectParams(EffectType(type)).empty() || type % 6) continue;
        EffectSlot e;
        e.uid = p.newId();
        e.type = EffectType(type);
        e.params = defaultValues(effectParams(e.type));
        p.track(k)->effects.push_back(e);
    }
    const int bus = p.addTrack(TrackKind::Bus, InstrumentType::Sampler, QStringLiteral("Bus")).id;
    p.track(k)->sends.push_back({ bus, 0.4f });
    std::vector<Note> notes;
    for (int i = 0; i < 8; ++i) { Note n; n.start = i * TICKS_PER_STEP; n.length = 20; n.key = 50 + i; n.roll = 1 + i % 3; n.chance = 0.5f; notes.push_back(n); }
    exchange::addClip(p, k, exchange::addPattern(p, notes, bar), 0, 2 * bar, 24);
    const int audio = p.addTrack(TrackKind::Audio, InstrumentType::Sampler, QStringLiteral("Audio")).id;
    Clip c;
    c.id = p.newId();
    c.type = ClipType::Audio;
    c.track = audio;
    c.length = bar;
    c.audioPath = sound;
    c.sourceBpm = 100;
    c.fadeIn = 24;
    p.clips.push_back(c);
    Clip a;
    a.id = p.newId();
    a.type = ClipType::Automation;
    a.track = k;
    a.paramId = QStringLiteral("tr/%1/vol").arg(k);
    a.points = { { 0, 0.2f }, { bar, 0.8f } };
    a.length = bar;
    p.clips.push_back(a);
    p.tempos = { { bar, 150, true }, { 2 * bar, 90, false } };
    p.markers = { { 0, QStringLiteral("Intro") }, { bar, QStringLiteral("Verse") } };
}

} // namespace

int runDamageSelfTest(int count, unsigned seed) {
    Bench b;
    b.count = count;
    b.damage.rng.seed(seed);
    fprintf(stderr, "seed %u\n", seed);
    Damage& d = b.damage;
    const auto file = [&](const char* name) { return b.dir.filePath(QString::fromLatin1(name)); };
    std::vector<float> x(RATE / 2);
    for (size_t i = 0; i < x.size(); ++i) x[i] = 0.5f * std::sin(float(i) * 0.05f);
    SampleCache::writeWav(file("tone.wav"), x.data(), x.data(), int(x.size()), RATE, 16);
    b.engine.prepareOffline(RATE);

    // ---- Our projects ----
    compose(b, file("tone.wav"));
    const QJsonObject song = b.app.project().toJson();
    const QByteArray songText = QJsonDocument(song).toJson(QJsonDocument::Compact);
    b.run("projects", "hstudio", [&] {
        if (!d.draw(4)) return d.text(songText);
        QJsonValue v = song;
        for (int k = 1 + d.draw(4); k > 0; --k) v = d.json(v);
        return QJsonDocument(v.toObject()).toJson(QJsonDocument::Compact);
    }, [&](const QString& path) {
        Project p;
        return !p.load(path) || (b.usable(p) && b.live(p));
    });

    // ---- Those of others ----
    {
        exchange::Song s;
        s.title = QStringLiteral("Song");
        s.length = 4 * TICKS_PER_BAR;
        s.markers = { { 0, QStringLiteral("Intro") } };
        exchange::Line line;
        line.name = QStringLiteral("Keys");
        line.color = QColor(200, 90, 40);
        line.instrument = true;
        line.sound = file("tone.wav");
        std::vector<Note> notes;
        for (int i = 0; i < 16; ++i) { Note n; n.start = i * TICKS_PER_STEP; n.length = 24; n.key = 48 + i; notes.push_back(n); }
        line.parts = { { 0, TICKS_PER_BAR, QStringLiteral("A"), notes }, { 2 * TICKS_PER_BAR, TICKS_PER_BAR, QStringLiteral("B"), notes } };
        s.lines = { line, line };
        s.lines[1].instrument = false;
        s.lines[1].sound.clear();
        s.lines[1].recording = file("tone.wav");
        s.lines[1].seconds = 0.5;
        QStringList told;
        QString error;
        const auto opened = [&](bool (*read)(const QString&, Project&, QStringList*, QString*)) {
            return [&b, &d, read](const QString& path) {
                Project p;
                QStringList notes;
                QString why;
                if (!read(path, p, &notes, &why)) return !why.isEmpty();
                return b.usable(p) && (d.draw(4) || b.live(p));
            };
        };
        if (flp::write(file("song.flp"), s, &told, &error)) {
            const QByteArray good = Bench::contents(file("song.flp"));
            b.run("FL Studio", "flp", [&] { return d.bytes(good); }, opened(flp::read));
        } else b.check(false, QStringLiteral("an FL Studio project is written: ") + error);
        if (als::write(file("song.als"), s, &told, &error)) {
            // Damaged once it is unpacked: packed, nearly every change is refused at once
            QByteArray good = Bench::contents(file("song.als"));
            const QByteArray packed = good;
            if (!good.startsWith("<?xml")) good = unzipped(good);
            b.run("Ableton Live", "als", [&] { return d.draw(8) ? d.text(good) : d.bytes(packed); }, opened(als::read));
        } else b.check(false, QStringLiteral("a Live set is written: ") + error);
        midi::Time time;
        time.bpm = 100;
        time.tempos = { { TICKS_PER_BAR, 140, false } };
        time.meter = { 3, 4 };
        if (midi::write(file("song.mid"), { { QStringLiteral("Keys"), notes }, { QStringLiteral("Bass"), notes } }, time, &error)) {
            const QByteArray good = Bench::contents(file("song.mid"));
            b.run("MIDI", "mid", [&] { return d.bytes(good); }, [&](const QString& path) {
                std::vector<midi::Track> tracks;
                midi::Time t;
                QString why;
                if (!midi::read(path, tracks, &t, &why)) return !why.isEmpty();
                for (const auto& x : tracks) for (const Note& n : x.notes) if (n.start < 0 || n.length < 1 || n.key < 0 || n.key > 127) return false;
                for (const TempoPoint& p : t.tempos) if (!(p.bpm > 0) || p.tick < 0) return false;
                return std::isfinite(t.bpm);
            });
        } else b.check(false, QStringLiteral("a MIDI file is written: ") + error);
        const score::Score sheet = score::fromNotes({ { QStringLiteral("Keys"), notes } }, 100, { 4, 4 });
        if (score::writeXml(file("song.musicxml"), sheet, QStringLiteral("Song"), {}, &error)) {
            const QByteArray good = Bench::contents(file("song.musicxml"));
            b.run("MusicXML", "musicxml", [&] { return d.text(good); }, [&](const QString& path) {
                std::vector<NoteTrack> tracks;
                double bpm = 120;
                QString why;
                TimeSignature meter;
                if (!score::readXml(path, tracks, &bpm, &why, &meter)) return !why.isEmpty();
                for (const auto& x : tracks) for (const Note& n : x.notes) if (n.start < 0 || n.length < 1 || n.key < 0 || n.key > 127) return false;
                return std::isfinite(bpm);
            });
        } else b.check(false, QStringLiteral("a score is written: ") + error);
    }

    // ---- Sounds ----
    {
        const QByteArray wav = Bench::contents(file("tone.wav")).left(9000);
        b.run("WAV", "wav", [&] { return d.bytes(wav); }, [&](const QString& path) {
            const SamplePtr s = SampleCache::decodeFile(path, RATE);
            if (!s) return true;
            SampleCache::detectTransients(*s);
            return s->left.size() == s->right.size() && s->sampleRate > 0;
        });
        const QByteArray bank = soundFontForTests();
        const auto played = [&](const QString& path) {
            const QStringList names = soundbank::presets(path);
            for (int i = 0; i < std::min<int>(3, int(names.size())); ++i) {
                const auto preset = soundbank::load(path, i);
                if (!preset) continue;
                SoundBankInstrument inst;
                Track t;
                t.type = InstrumentType::SoundFont;
                t.params = defaultValues(instrumentParams(t.type));
                inst.prepare(RATE);
                inst.setPreset(preset);
                std::vector<float> l(128), r(128);
                for (int k = 0; k < 40; ++k) {
                    std::vector<NoteEvent> events;
                    if (k % 8 == 0) { events.push_back({ 0, true, 30 + k, 1.f, false, k }); events.push_back({ 64, false, 30 + k, 0, false, k }); }
                    std::fill(l.begin(), l.end(), 0.f);
                    std::fill(r.begin(), r.end(), 0.f);
                    inst.process(l.data(), r.data(), 128, events, t);
                    for (int s = 0; s < 128; ++s) if (!std::isfinite(l[size_t(s)]) || !std::isfinite(r[size_t(s)])) return false;
                }
            }
            return true;
        };
        // The sounds are most of the file: what describes them comes after
        const qsizetype words = bank.lastIndexOf("pdta");
        b.run("SoundFont", "sf2", [&] { return d.draw(4) ? bank.left(words) + d.bytes(bank.mid(words)) : d.bytes(bank); }, played);
        const QByteArray sfz = "<control> default_path=" + QFileInfo(file("tone.wav")).absolutePath().toUtf8() + "/\n<global> ampeg_release=0.5 loop_mode=loop_continuous loop_start=100 loop_end=4000\n"
            "<group> lovel=0 hivel=64 pan=-50 cutoff=800 resonance=6 fil_type=lpf_2p lfo01_freq=5 seq_length=2 seq_position=1\n<region> sample=tone.wav lokey=20 hikey=60 pitch_keycenter=50 tune=-20 transpose=3\n"
            "<region> sample=tone.wav key=61 offset=200 end=9000 ampeg_attack=0.01 ampeg_decay=0.2 ampeg_sustain=40 volume=-6 lorand=0 hirand=0.5\n";
        b.run("SFZ", "sfz", [&] { return d.text(sfz); }, played);
    }

    // ---- Archives ----
    {
        QString error;
        QDir(b.dir.path()).mkpath(QStringLiteral("in/sub"));
        QFile::copy(file("song.mid"), file("in/a.mid"));
        QFile::copy(file("song.mid"), file("in/sub/b.mid"));
        archive::create(file("in"), QString(), file("pack.zip"), &error);
        const QByteArray good = Bench::contents(file("pack.zip"));
        b.run("ZIP", "zip", [&] { return d.bytes(good); }, [&](const QString& path) {
            const QString out = file("out/deep/er");
            QDir(file("out")).removeRecursively();
            QDir().mkpath(out);
            QString why;
            const bool ok = archive::extract(path, out, 1 << 20, &why);
            // Nothing is written next to the folder
            return (ok || !why.isEmpty()) && QDir(file("out/deep")).entryList(QDir::AllEntries | QDir::NoDotAndDotDot).size() == 1 && QDir(file("out")).entryList(QDir::AllEntries | QDir::NoDotAndDotDot).size() == 1;
        });
    }

    b.app.newProject(QString());
    b.engine.shutdown();
    fprintf(stderr, b.failures ? "SELFTEST FAILED\n" : "SELFTEST OK\n");
    return b.failures;
}

} // namespace halfstar
