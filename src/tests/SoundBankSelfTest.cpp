// SoundFont and SFZ files made here, read, played and measured
#include "SamplingSelfTest.h"
#include "audio/Sample.h"
#include "audio/SoundBankFiles.h"
#include "audio/SoundBankInstrument.h"
#include "core/App.h"
#include "core/OwnInstruments.h"
#include "core/PluginManager.h"
#include "core/ProjectStore.h"
#include "ui/TrackActions.h"
#include "vst/PluginHost.h"

#include <QDir>
#include <QFile>
#include <QApplication>
#include <QProgressDialog>
#include <QTemporaryDir>
#include <QTimer>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>

namespace halfstar {

namespace {

constexpr int RATE = 48000;
int failures = 0;
void check(bool ok, const char* what) { fprintf(stderr, "%s %s\n", ok ? "PASS" : "FAIL", what); failures += !ok; }

bool write(const QString& path, const QByteArray& data) { QFile f(path); return f.open(QIODevice::WriteOnly) && f.write(data) == data.size(); }

// --- A SoundFont, piece by piece ---
void u8(QByteArray& b, int v) { b.append(char(v)); }
void u16(QByteArray& b, int v) { u8(b, v & 255); u8(b, (v >> 8) & 255); }
void u32(QByteArray& b, quint32 v) { u16(b, int(v & 0xffff)); u16(b, int(v >> 16)); }
void name(QByteArray& b, const char* text) { b.append(QByteArray(text).leftJustified(20, '\0', true)); }
QByteArray chunk(const char* id, QByteArray body) { QByteArray b(id); u32(b, quint32(body.size())); if (body.size() & 1) body.append('\0'); return b + body; }

struct Gen { int id, value; };
using Zones = std::vector<std::vector<Gen>>;

void bags(const Zones& zones, QByteArray& bag, QByteArray& gen, int& count) {
    for (const auto& z : zones) {
        u16(bag, count); u16(bag, 0);
        for (const Gen& g : z) { u16(gen, g.id); u16(gen, g.value); ++count; }
    }
}

// "Tone": a sine of 480 Hz at 48 kHz, looped, from the left (keys 0-59) or the middle. "Kit": two sounds of one class
QByteArray soundFont() {
    QByteArray smpl;
    constexpr int TONE = 4800, HIT = 24000;
    for (int i = 0; i < TONE; ++i) u16(smpl, int(std::lround(16000 * std::sin(2 * M_PI * i / 100.0))));
    smpl.append(QByteArray(92, '\0'));
    for (int i = 0; i < HIT; ++i) u16(smpl, 8000);
    smpl.append(QByteArray(92, '\0'));

    const int range = 43, sample = 53;
    const std::vector<Zones> instruments {
        { { { 54, 1 }, { 38, -1200 } },                         // for every zone: looped, half a second to die
          { { range, 59 << 8 }, { 17, -500 }, { sample, 0 } },  // low keys: on the left
          { { range, 60 | 127 << 8 }, { sample, 0 } } },
        { { { range, 42 | 42 << 8 }, { 57, 1 }, { sample, 1 } },
          { { range, 46 | 46 << 8 }, { 57, 1 }, { sample, 1 } } }
    };
    QByteArray inst, ibag, igen, phdr, pbag, pgen;
    int gens = 0;
    for (size_t i = 0; i < instruments.size(); ++i) { name(inst, "I"); u16(inst, int(ibag.size() / 4)); bags(instruments[i], ibag, igen, gens); }
    name(inst, "EOI"); u16(inst, int(ibag.size() / 4));
    u16(ibag, gens); u16(ibag, 0); u32(igen, 0);

    // The drums are written first: they are listed last. "High" is the tone, an octave up
    struct P { const char* name; int program, bank; Zones zones; };
    const std::vector<P> presets { { "Kit", 0, 128, { { { 41, 1 } } } }, { "Tone", 0, 0, { { { 41, 0 } } } }, { "High", 1, 0, { { { 51, 12 }, { 41, 0 } } } } };
    gens = 0;
    for (const P& p : presets) { name(phdr, p.name); u16(phdr, p.program); u16(phdr, p.bank); u16(phdr, int(pbag.size() / 4)); u32(phdr, 0); u32(phdr, 0); u32(phdr, 0); bags(p.zones, pbag, pgen, gens); }
    name(phdr, "EOP"); u16(phdr, 0); u16(phdr, 0); u16(phdr, int(pbag.size() / 4)); u32(phdr, 0); u32(phdr, 0); u32(phdr, 0);
    u16(pbag, gens); u16(pbag, 0); u32(pgen, 0);

    QByteArray shdr;
    const auto recording = [&](const char* n, int start, int end, int from, int to) { name(shdr, n); u32(shdr, quint32(start)); u32(shdr, quint32(end)); u32(shdr, quint32(from)); u32(shdr, quint32(to)); u32(shdr, RATE); u8(shdr, 69); u8(shdr, 0); u16(shdr, 0); u16(shdr, 1); };
    recording("tone", 0, TONE, 1000, 4000);
    recording("hit", TONE + 46, TONE + 46 + HIT, 0, 0);
    recording("EOS", 0, 0, 0, 0);

    const QByteArray data = chunk("LIST", "sdta" + chunk("smpl", smpl));
    const QByteArray hydra = chunk("LIST", "pdta" + chunk("phdr", phdr) + chunk("pbag", pbag) + chunk("pmod", QByteArray(10, '\0')) + chunk("pgen", pgen) + chunk("inst", inst)
                                               + chunk("ibag", ibag) + chunk("imod", QByteArray(10, '\0')) + chunk("igen", igen) + chunk("shdr", shdr));
    return chunk("RIFF", "sfbk" + data + hydra);
}

// --- Playing ---
struct Player {
    SoundBankInstrument inst;
    Track track;
    std::vector<float> l, r;
    explicit Player(soundbank::PresetPtr p) {
        track.type = InstrumentType::SoundFont;
        track.params = defaultValues(instrumentParams(track.type));
        inst.prepare(RATE);
        inst.setPreset(std::move(p));
    }
    void play(double seconds, const std::vector<NoteEvent>& events = {}) {
        for (int left = int(seconds * RATE), first = 1; left > 0; left -= 128, first = 0) {
            const int n = std::min(left, 128);
            l.resize(l.size() + size_t(n));
            r.resize(l.size());
            inst.process(l.data() + l.size() - n, r.data() + r.size() - n, n, first ? events : std::vector<NoteEvent>(), track);
        }
    }
    void on(int key, float velocity = 1.f) { play(0.001, { { 0, true, key, velocity, false, key } }); }
    void off(int key) { play(0.001, { { 0, false, key, 0, false, key } }); }
    static float level(const std::vector<float>& x, double from, double to) {
        float m = 0;
        for (size_t i = size_t(from * RATE); i < std::min(x.size(), size_t(to * RATE)); ++i) m = std::max(m, std::abs(x[i]));
        return m;
    }
    double hertz(double from, double to) const {    // from the moments it goes up through zero
        double first = -1, last = -1;
        int turns = -1;
        for (size_t i = size_t(from * RATE) + 1; i < std::min(l.size(), size_t(to * RATE)); ++i)
            if (r[i - 1] < 0 && r[i] >= 0) { last = double(i) - r[i] / (r[i] - r[i - 1]); if (first < 0) first = last; ++turns; }
        return turns > 0 ? turns * RATE / (last - first) : 0;
    }
};

void soundFonts(const QTemporaryDir& dir) {
    const QString path = dir.filePath(QStringLiteral("Test.sf2"));
    const QByteArray good = soundFont();
    write(path, good);
    QString error;
    check(soundbank::presets(path, &error) == QStringList({ "Tone", "High", "Drums · Kit" }), "SoundFont: the names of the presets, in order");
    const auto tone = soundbank::load(path, 0, &error);
    check(tone && tone->zones.size() == 2 && soundbank::load(path, 0) == tone, "SoundFont: a preset is read once");
    if (!tone) return;
    {
        Player p(tone);
        p.on(69); p.play(1);
        const float held = p.level(p.r, 0.8, 1);
        check(std::abs(p.hertz(0.1, 0.9) - 480) < 0.5 && held > 0.2f && std::abs(p.level(p.l, 0.8, 1) - held) < 1e-4f, "SoundFont: in tune, held by its loop");
        float step = 0;
        for (size_t i = 1; i < p.l.size(); ++i) step = std::max(step, std::abs(p.l[i] - p.l[i - 1]));
        check(step < held * 0.07f, "SoundFont: the loop does not click");
        p.off(69); p.play(1);
        check(p.level(p.l, 1.05, 1.1) > 0.01f && p.level(p.l, 1.6, 2) < 1e-4f && p.inst.isSilent(), "SoundFont: dies away when the key is let go");
    }
    {
        Player p(tone), soft(tone), up(soundbank::load(path, 1));
        p.on(57); p.play(0.2);
        check(p.level(p.l, 0.1, 0.2) > 0.2f && p.level(p.r, 0.1, 0.2) < 1e-4f, "SoundFont: zones by key, and their place");
        soft.on(69, 0.5f); soft.play(0.2);
        check(std::abs(soft.level(soft.l, 0.1, 0.2) / p.level(p.l, 0.1, 0.2) - 0.25f) < 0.02f, "SoundFont: velocity");
        up.on(69); up.play(0.5);
        check(std::abs(up.hertz(0.1, 0.4) - 960) < 1, "SoundFont: settings of the preset on top of those of the instrument");
    }
    {
        Player p(soundbank::load(path, 2));
        p.on(46); p.play(0.1);
        const float open = p.level(p.l, 0.05, 0.1);
        p.on(42); p.play(0.1);
        check(open > 0.05f && p.level(p.l, 0.15, 0.2) < open * 1.05f, "SoundFont: a closed hi-hat stops the open one");
        p.play(3);      // two octaves lower, it lasts four times longer
        check(p.inst.isSilent(), "SoundFont: a sound without a loop ends by itself");
    }
    // Files come from anywhere: a damaged one may be refused or sound wrong, never more
    unsigned seed = 1;
    const auto random = [&seed](int n) { seed = seed * 1664525u + 1013904223u; return int((seed >> 8) % unsigned(n)); };
    const QString bad = dir.filePath(QStringLiteral("Bad.sf2"));
    const qsizetype tables = good.indexOf("pdta");
    int readable = 0;
    for (int i = 0; i < 400; ++i) {
        QByteArray d = good;
        if (i % 4 == 0) d.truncate(random(int(d.size())));
        else for (int k = 1 + random(12); k > 0; --k) d[tables + random(int(d.size() - tables))] = char(random(256));
        write(bad, d);
        const QStringList names = soundbank::sf2::presets(bad, nullptr);
        for (int n = 0; n < std::min<int>(3, int(names.size())); ++n) {
            const auto preset = soundbank::sf2::load(bad, n, nullptr);
            if (!preset) continue;
            ++readable;
            Player p(preset);
            for (const int key : { 0, 42, 46, 69, 127 }) p.on(key);
            p.play(0.05);
            for (const int key : { 0, 42, 46, 69, 127 }) p.off(key);
            p.play(0.05);
        }
    }
    check(readable > 50, "SoundFont: damaged files do no harm");
}

void sfzFiles(const QTemporaryDir& dir) {
    QDir(dir.path()).mkpath(QStringLiteral("Lib/Samples/Deep"));
    const auto flat = [&](const char* file, float level, int frames = RATE) {
        const std::vector<float> x(size_t(frames), level);
        SampleCache::writeWav(dir.filePath(QStringLiteral("Lib/Samples/") + QLatin1String(file)), x.data(), x.data(), frames, RATE, 24);
    };
    flat("Soft note.wav", 0.1f); flat("Loud.wav", 0.2f); flat("Deep/One.wav", 0.3f); flat("Deep/Two.wav", 0.4f); flat("Short.wav", 0.2f, 2000);
    const QString path = dir.filePath(QStringLiteral("Lib/Test.sfz"));
    write(dir.filePath(QStringLiteral("Lib/more.txt")), "<region> key=72 sample=Short.wav loop_mode=loop_continuous loop_start=100 loop_end=1899 ampeg_release=0.2\n");
    write(path, "// a comment\n<control> default_path=samples\\\n#define $LOUD 100\n"
                "<global> amp_veltrack=0 ampeg_release=0.05\n"
                "<group> key=c4 /* between\n two lines */\n<region> sample=Soft note.wav hivel=99\n<region> sample=LOUD.WAV lovel=$LOUD volume=6.0206\n"
                "<group> key=62 seq_length=2\n<region> seq_position=1 sample=deep\\one.wav <region> seq_position=2 sample=Deep/Two.wav\n"
                "<group>\n<region> key=64 sample=Loud.wav trigger=release\n<region> key=65 sample=Loud.wav locc64=64\n<region> key=66 sample=Loud.wav pan=100\n<region> key=67 sample=missing.wav\n"
                "#include \"more.txt\"\n");
    QString error;
    check(soundbank::presets(path, &error) == QStringList("Test"), "SFZ: one preset, called after the file");
    const auto preset = soundbank::load(path, 0, &error);
    check(preset && preset->zones.size() == 6 && error.contains(QStringLiteral("1 sounds")), "SFZ: regions, and what is missing");
    if (!preset) return;
    check(soundbank::filesOf(path).size() == 6, "SFZ: the files it needs");
    const auto heard = [&](Player& p, int key, float velocity = 1.f) {      // without the 0.5 of the instrument
        const double from = double(p.r.size()) / RATE;
        p.on(key, velocity); p.play(0.1);
        const float level = p.level(p.r, from + 0.05, from + 0.1) * 2;
        p.off(key); p.play(0.3);
        return level;
    };
    const auto near = [](float a, float b) { return std::abs(a - b) < 0.004f; };
    Player p(preset);
    check(near(heard(p, 60, 0.5f), 0.1f) && near(heard(p, 60, 1.f), 0.4f), "SFZ: velocity layers, volume, definitions, names of notes");
    check(near(heard(p, 62), 0.3f) && near(heard(p, 62), 0.4f) && near(heard(p, 62), 0.3f), "SFZ: sounds that take turns");
    check(heard(p, 64) == 0 && heard(p, 65) == 0 && near(heard(p, 66), 0.2f), "SFZ: what a pedal or the end of a note plays is left out");
    p.on(72); p.play(1);
    check(p.level(p.r, double(p.r.size()) / RATE - 0.1, 1e9) > 0.09f, "SFZ: loops, included files");
    p.inst.allNotesOff();

    const QString keys = dir.filePath(QStringLiteral("Lib/Keys.sfz"));
    write(keys, "<global> sw_lokey=24 sw_hikey=25 sw_default=25 amp_veltrack=0\n<group> sw_last=24 sw_label=Long notes\n<region> key=60 sample=Samples/Loud.wav\n"
                "<group> sw_last=25 sw_label=Short\n<region> key=60 sample=Samples/Deep/Two.wav\n");
    check(soundbank::presets(keys) == QStringList({ "Short", "Long notes" }), "SFZ: articulations are presets");
    Player first(soundbank::load(keys, 0)), second(soundbank::load(keys, 1));
    check(near(heard(first, 60), 0.4f) && near(heard(second, 60), 0.2f), "SFZ: each articulation has its sounds");
}

// In a project: played, saved, opened again; and what happens when the sound card changes its rate
void inProject(const QTemporaryDir& dir) {
    App& app = App::get();
    app.newProject(QStringLiteral("halfstar.basic"));
    { auto g = app.project().lock(); Project& p = app.project(); p.clear(); p.tracks.clear(); p.clips.clear(); p.patterns.clear(); p.master.effects.clear(); p.loopEnd = TICKS_PER_BAR; }
    app.notifyChanged(true);
    const QString path = dir.filePath(QStringLiteral("Test.sf2"));
    const int id = dropOnTrack(0, path);
    { auto g = app.project().lock(); const Track* t = app.project().track(id); check(t && t->type == InstrumentType::SoundFont && t->samplePath == path && t->name == QStringLiteral("Test"), "a SoundFont dropped in the project is a track"); if (!t) return; }
    {
        auto g = app.project().lock();
        app.project().track(id)->bankPreset = 1;
        const int clip = app.project().addNoteClip(id, 0, TICKS_PER_BAR).id;
        Note n;
        n.key = 69;
        n.length = TICKS_PER_BAR;
        app.project().pattern(app.project().clip(clip)->patternId)->notes.push_back(n);
        ++app.project().structureVersion;
    }
    app.notifyChanged(true);
    const auto pitch = [&](float rate) {
        app.engine().prepareOffline(rate);
        app.engine().setPosition(0);
        app.engine().play();
        std::vector<float> all, buffer(960);
        for (int i = 0; i < 50; ++i) { app.engine().audioCallback(buffer.data(), 480); for (int k = 0; k < 480; ++k) all.push_back(buffer[size_t(k) * 2]); }
        app.engine().stop();
        int turns = 0;
        for (size_t i = 12001; i < all.size(); ++i) turns += all[i - 1] < 0 && all[i] >= 0;
        return turns * double(rate) / double(all.size() - 12001);
    };
    check(std::abs(pitch(48000) - 960) < 5, "the engine plays the chosen preset");
    check(std::abs(pitch(44100) - 960) < 5, "in tune at another sample rate");
    app.engine().prepareOffline(48000);
    const QString saved = dir.filePath(QStringLiteral("Song/Song.hstudio"));
    QDir(dir.path()).mkpath(QStringLiteral("Song"));
    QString error;
    { auto g = app.project().lock(); ProjectStore::collectSamples(app.project(), dir.filePath(QStringLiteral("Song"))); }
    check(app.saveProject(saved, &error) && app.openProject(saved, &error), "save and open");
    auto g = app.project().lock();
    const Track* t = app.project().track(id);
    check(t && t->bankPreset == 1 && t->samplePath == path, "the file stays where it is, the preset is kept");
}

// A plugin that is made of a sound: it is given to it by the engine, and follows the project
void givenToPlugin(const QTemporaryDir& dir) {
    if (!PluginManager::instance().hasFeature(QStringLiteral("instrument:Granular"))) return;
    App& app = App::get();
    app.newProject(QStringLiteral("halfstar.basic"));
    const QString silent = dir.filePath(QStringLiteral("silent.wav"));
    const std::vector<float> nothing(RATE, 0.f);
    SampleCache::writeWav(silent, nothing.data(), nothing.data(), RATE, RATE);
    { auto g = app.project().lock(); Project& p = app.project(); p.clear(); p.tracks.clear(); p.clips.clear(); p.patterns.clear(); p.master.effects.clear(); p.loopEnd = TICKS_PER_BAR; }
    app.notifyChanged(true);
    app.engine().prepareOffline(RATE);
    const int id = dropOnTrack(0, QStringLiteral("native:Granular"));
    const auto level = [&] {
        app.engine().setPosition(0);
        app.engine().liveNote(id, 60, 1.f, true);
        std::vector<float> buffer(960);
        float m = 0;
        for (int i = 0; i < 60; ++i) { app.engine().audioCallback(buffer.data(), 480); for (const float v : buffer) if (i > 30) m = std::max(m, std::abs(v)); }
        app.engine().allLiveNotesOff();
        for (int i = 0; i < 200; ++i) app.engine().audioCallback(buffer.data(), 480);
        return m;
    };
    const float own = level();
    dropOnTrack(id, silent);
    { auto g = app.project().lock(); const Track* t = app.project().track(id); check(own > 0.02f && t && t->samplePath == silent && isNative(t->type), "a sound dropped on a granular track goes into it"); }
    check(level() < 1e-4f, "the plugin plays the sound it is given");
    const QString saved = dir.filePath(QStringLiteral("Grains/Grains.hstudio"));
    QDir(dir.path()).mkpath(QStringLiteral("Grains"));
    QString error;
    { auto g = app.project().lock(); ProjectStore::collectSamples(app.project(), dir.filePath(QStringLiteral("Grains"))); }
    check(app.saveProject(saved, &error) && app.openProject(saved, &error), "save and open a granular track");
    { auto g = app.project().lock(); const Track* t = app.project().track(id); check(t && t->samplePath.startsWith(dir.filePath(QStringLiteral("Grains"))) && QFile::exists(t->samplePath), "its sound is copied in the project"); }
    check(level() < 1e-4f, "and given again when the project opens");
    app.undo();
}

// Instruments of our own: a synth sampled note by note, and recordings spread on the keyboard
void ownInstruments(const QTemporaryDir& dir) {
    // A held chord that beats: its loop is not heard
    {
        const auto at = [](int i) { double v = 0; for (const double hz : { 220.0, 220.7, 331.1, 439.2 }) v += 0.15 * std::sin(2 * M_PI * hz * i / RATE); return float(v); };
        std::vector<float> l, r;
        for (int i = 0; i < 4 * RATE; ++i) { l.push_back(at(i)); r.push_back(at(i + 300)); }
        const int start = own::makeLoop(l, r, RATE);
        float step = 0, usual = 0;
        for (size_t i = 1; i < l.size(); ++i) usual = std::max(usual, std::abs(l[i] - l[i - 1]));
        if (start > 0) step = std::max(std::abs(l[size_t(start)] - l.back()), std::abs(r[size_t(start)] - r.back()));
        check(start > 2 * RATE - RATE / 10 && start < 3 * RATE + RATE / 10 && step <= usual * 1.2f, "a loop in a held note joins without a step");
        std::vector<float> a(RATE, 0.1f), b(RATE, 0.1f);
        check(own::makeLoop(a, b, RATE) == 0, "no loop in a short sound");
    }
    App& app = App::get();
    app.newProject(QStringLiteral("halfstar.basic"));
    int id;
    {
        auto g = app.project().lock();
        Project& p = app.project();
        p.clear(); p.tracks.clear(); p.clips.clear(); p.patterns.clear(); p.master.effects.clear();
        id = p.addTrack(TrackKind::Instrument, InstrumentType::Synth, QStringLiteral("Test: synth/one")).id;
        const auto& infos = instrumentParams(InstrumentType::Synth);
        for (size_t i = 0; i < infos.size(); ++i) if (infos[i].name == QStringLiteral("Release")) p.track(id)->params[i] = 0.5f;
    }
    app.notifyChanged(true);
    app.engine().prepareOffline(RATE);
    own::Detail detail;
    detail.lowKey = 57;
    detail.highKey = 69;
    detail.step = 12;
    detail.velocities = { 64, 127 };
    detail.held = 3;
    QString error;
    const QString file = own::sample(id, detail, nullptr, &error);
    fprintf(stderr, "     %s %s\n", qPrintable(file), qPrintable(error));
    const auto preset = file.isEmpty() ? nullptr : soundbank::load(file, 0, &error);
    check(preset && preset->zones.size() == 4 && error.isEmpty(), "a synth is sampled: two keys, two strengths");
    if (!preset) return;
    // The synth itself, and what was made of it
    const auto original = [&](int key, float velocity, double seconds, double held) {
        QString why;
        std::vector<float> out;
        auto plug = PluginHost::load(PluginManager::instance().nativeBundle(nativeProvides(InstrumentType::Synth)), true, RATE, 512, &why);
        Track t;
        { auto g = app.project().lock(); t = *app.project().track(id); }
        if (!plug) return out;
        AudioEngine::warmUp(*plug, t.params, instrumentParams(t.type));
        plug->reset();
        for (int b = 0; b < int(seconds * RATE / 128); ++b) {
            std::vector<float> l(128, 0.f), r(128, 0.f);
            std::vector<NoteEvent> ev;
            if (!b) ev.push_back({ 0, true, key, velocity, false, 1 });
            if (b == int(held * RATE / 128)) ev.push_back({ 0, false, key, 0.f, false, 1 });
            plug->process(l.data(), r.data(), 128, ev, TransportInfo { 120.0, 0.0, true });
            out.insert(out.end(), r.begin(), r.end());
        }
        return out;
    };
    const auto rms = [](const std::vector<float>& x, double from, double to) { double sum = 0; int n = 0; for (size_t i = size_t(from * RATE); i < std::min(x.size(), size_t(to * RATE)); ++i, ++n) sum += double(x[i]) * x[i]; return std::sqrt(sum / std::max(1, n)); };
    const auto decibels = [](double a, double b) { return 20 * std::log10(std::max(a, 1e-9) / std::max(b, 1e-9)); };
    double worst = 0;
    for (const auto& [key, velocity] : { std::pair(57, 127), std::pair(69, 127), std::pair(69, 64) }) {
        Player p(preset);
        p.track.params[BankP::Gain] = 6.02f;
        p.on(key, float(velocity) / 127.f);
        p.play(1);
        worst = std::max(worst, std::abs(decibels(rms(p.r, 0.3, 0.9), rms(original(key, float(velocity) / 127.f, 1, 9), 0.3, 0.9))));
    }
    fprintf(stderr, "     %.2f dB away at most\n", worst);
    check(worst < 0.7, "it is as loud as the synth, soft or hard");
    {
        Player p(preset);
        p.track.params[BankP::Gain] = 6.02f;
        p.on(69);
        p.play(8);
        // Its voices beat against each other: every part is compared with the synth at the same moment
        const auto real = original(69, 1, 8, 9);
        double away = 0;
        for (double t = 1; t < 7.8; t += 0.4) away = std::max(away, std::abs(decibels(rms(p.r, t, t + 0.4), rms(real, t, t + 0.4))));
        fprintf(stderr, "     held: %.2f dB away at most\n", away);
        check(away < 3, "a note is held for as long as wanted");
    }
    {
        Player p(preset);
        p.track.params[BankP::Gain] = 6.02f;
        p.on(69);
        p.play(1.5);
        p.off(69);
        p.play(0.6);
        const auto real = original(69, 1, 2.5, 1.5);
        double away = 0;
        for (double t = 1.5; t < 1.9; t += 0.05) {
            const double a = decibels(rms(p.r, t, t + 0.05), 1), b = decibels(rms(real, t, t + 0.05), 1);
            fprintf(stderr, "     %.2f s after the key: %.1f dB, the synth %.1f dB\n", t - 1.5, a, b);
            away = std::max(away, std::abs(a - b));
        }
        check(away < 2, "it dies away as the synth does");
    }
    check(own::sample(id, detail, [](double) { return false; }, &error).isEmpty() && !QFileInfo::exists(QFileInfo(file).absolutePath() + QStringLiteral(" 2")), "given up: nothing is left behind");
    // A drum is over before its key is let go: neither a loop nor a release
    {
        const int tom = dropOnTrack(0, QStringLiteral("preset:Drum|Deep tom"));
        own::Detail one;
        one.lowKey = one.highKey = 60;
        const QString drum = own::sample(tom, one, nullptr, &error);
        QFile f(drum);
        const QString text = f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
        check(!tom || (text.contains(QStringLiteral("loop_mode=one_shot")) && !text.contains(QStringLiteral("ampeg_release"))), "a drum has no loop and no release");
        f.close();
        if (drum.startsWith(own::folder() + QLatin1Char('/'))) QDir(QFileInfo(drum).absolutePath()).removeRecursively();
        auto g = app.project().lock();
        auto& tracks = app.project().tracks;
        std::erase_if(tracks, [&](const Track& t) { return t.id == tom; });
    }
    app.notifyChanged(true);
    app.commit(QStringLiteral("Test"));
    // From the menu of the track: a new one below, and undone at once
    sampleInstrument(id, false);
    {
        QString made;
        {
            auto g = app.project().lock();
            const auto& tracks = app.project().tracks;
            if (tracks.size() == 2 && tracks[0].id == id && tracks[1].type == InstrumentType::SoundFont) made = tracks[1].samplePath;
        }
        const auto whole = made.isEmpty() ? nullptr : soundbank::load(made, 0, &error);
        check(whole && whole->zones.size() == 19, "a track is sampled from its menu");
        app.undo();
        auto g = app.project().lock();
        check(app.project().tracks.size() == 1, "and undone in one step");
        if (made.startsWith(own::folder() + QLatin1Char('/'))) QDir(QFileInfo(made).absolutePath()).removeRecursively();
    }
    // Cancel, in the window that shows how far it is
    {
        QTimer cancel;
        QObject::connect(&cancel, &QTimer::timeout, [] { for (QWidget* w : QApplication::topLevelWidgets()) if (auto* d = qobject_cast<QProgressDialog*>(w)) d->cancel(); });
        cancel.start(1);
        const QStringList before = own::list();
        sampleInstrument(id, false);
        auto g = app.project().lock();
        check(app.project().tracks.size() == 1 && own::list() == before, "cancelled: no track, no file");
    }
    // Recordings: the note is heard, whatever the name says of the octave
    QStringList files;
    const auto tone = [&](const QString& name, double hz) {
        std::vector<float> x;
        for (int i = 0; i < RATE; ++i) { double v = 0; for (int h = 1; h < 6; ++h) v += std::sin(2 * M_PI * hz * h * i / RATE) / h; x.push_back(float(0.3 * v * std::exp(-i / 30000.0))); }
        const QString path = dir.filePath(name);
        SampleCache::writeWav(path, x.data(), x.data(), RATE, RATE, 24);
        files << path;
    };
    tone(QStringLiteral("My guitar A4.wav"), 220 * std::exp2(20 / 1200.0));    // A3 for others, 20 cents too high
    tone(QStringLiteral("low.wav"), 110);
    tone(QStringLiteral("low again.wav"), 110);
    const QString mine = own::fromRecordings(files, &error);
    const auto guitar = mine.isEmpty() ? nullptr : soundbank::load(mine, 0, &error);
    check(guitar && guitar->zones.size() == 3, "an instrument from recordings");
    if (guitar) {
        Player p(guitar);
        p.on(57); p.play(0.5);
        const double a = p.hertz(0.05, 0.4);
        Player q(guitar);
        q.on(47); q.play(0.5);
        const double b = q.hertz(0.05, 0.4);
        fprintf(stderr, "     %.2f Hz, %.2f Hz\n", a, b);
        check(std::abs(a - 220) < 0.7 && std::abs(b - 123.47) < 0.5, "each key plays its note, in tune");
    }
    files.clear();
    tone(QStringLiteral("Kick 1.wav"), 60);
    tone(QStringLiteral("Snare 1.wav"), 180);
    const QString drums = own::fromRecordings(files, &error);
    const auto kit = drums.isEmpty() ? nullptr : soundbank::load(drums, 0, &error);
    check(kit && kit->zones.size() == 2 && kit->zones[0].lowKey == 36 && kit->zones[0].highKey == 36 && kit->zones[1].lowKey == 37, "drums get a key each");
    for (const QString& f : { file, mine, drums }) if (!f.isEmpty() && f.startsWith(own::folder() + QLatin1Char('/'))) QDir(QFileInfo(f).absolutePath()).removeRecursively();
}

} // namespace

QByteArray soundFontForTests() { return soundFont(); }

int runSoundBankSelfTest() {
    failures = 0;
    QTemporaryDir dir;
    soundFonts(dir);
    sfzFiles(dir);
    inProject(dir);
    givenToPlugin(dir);
    ownInstruments(dir);
    return failures;
}

} // namespace halfstar
