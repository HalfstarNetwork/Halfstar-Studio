// Listens to the engine with a ruler: clips made of single samples and of constant levels show
// exactly when things are heard, how loud, and whether a change makes a click.
#include "EngineSelfTest.h"
#include "core/App.h"
#include "core/Automation.h"
#include "core/ProjectStore.h"
#include "core/Section.h"
#include "core/StepTools.h"

#include <QFile>
#include <QTemporaryDir>
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace halfstar {

namespace {

constexpr int RATE = 48000;
constexpr int BLOCK = 480;

using Stereo = std::vector<float>;   // left samples only are looked at

struct Bench {
    App& app = App::get();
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
        SampleCache::writeWav(path, x.data(), x.data(), frames, RATE, 32);
        return path;
    }

    // An empty project at 120 BPM: a bar lasts 2 seconds, 96000 samples
    Project& fresh() {
        app.newProject(QStringLiteral("halfstar.basic"));
        Project& p = app.project();
        auto g = p.lock();
        p.clear();
        p.tracks.clear();
        p.clips.clear();
        p.patterns.clear();
        p.master.effects.clear();
        p.master.volume = unity();
        p.bpm = 120;
        p.loopStart = 0;
        p.loopEnd = TICKS_PER_BAR;
        p.looping = true;
        return p;
    }
    static float unity() { return std::sqrt(1.f / 1.4125f); }   // fader position that changes nothing

    int audioTrack(Project& p, const QString& name, const QString& file, int bars = 1) {
        const int id = p.addTrack(TrackKind::Audio, InstrumentType::Sampler, name).id;
        p.track(id)->volume = unity();
        Clip c;
        c.id = p.newId();
        c.type = ClipType::Audio;
        c.track = id;
        c.length = bars * TICKS_PER_BAR;
        c.audioPath = file;
        c.tempoSync = false;
        p.clips.push_back(c);
        return id;
    }
    int bus(Project& p, const QString& name) {
        const int id = p.addTrack(TrackKind::Bus, InstrumentType::Sampler, name).id;
        p.track(id)->volume = unity();
        return id;
    }
    void addLimiter(Project& p, Track& t) {
        EffectSlot e;
        e.uid = p.newId();
        e.type = EffectType::Limiter;
        e.params = defaultValues(effectParams(e.type));
        t.effects.push_back(e);
    }

    void start() {
        app.notifyChanged(true);
        app.engine().prepareOffline(RATE);
        app.engine().setPosition(0);
        app.engine().play();
    }
    Stereo listen(int frames) {
        std::vector<float> buf(2 * BLOCK);
        Stereo out;
        while (int(out.size()) < frames) {
            app.engine().audioCallback(buf.data(), BLOCK);
            for (int i = 0; i < BLOCK; ++i) out.push_back(buf[size_t(i) * 2]);
        }
        return out;
    }
    Stereo play(int frames) {
        start();
        Stereo out = listen(frames);
        app.engine().stop();
        return out;
    }
};

float level(const Stereo& x, size_t from, size_t to) {
    float m = 0;
    for (size_t i = from; i < to && i < x.size(); ++i) m = std::max(m, std::abs(x[i]));
    return m;
}
float biggestStep(const Stereo& x, size_t from) {
    float m = 0;
    for (size_t i = from + 1; i < x.size(); ++i) m = std::max(m, std::abs(x[i] - x[i - 1]));
    return m;
}
std::vector<int> peaks(const Stereo& x, float above) {
    std::vector<int> out;
    for (size_t i = 0; i < x.size(); ++i) if (std::abs(x[i]) > above) out.push_back(int(i));
    return out;
}

} // namespace

int runEngineSelfTest() {
    Bench b;
    const QString tick = b.sound(QStringLiteral("tick.wav"), 4 * 96000, [](int i) { return i == 1000 || i == 96000 + 40 ? 0.5f : 0.f; });
    const QString flat = b.sound(QStringLiteral("flat.wav"), 4 * 96000, [](int) { return 0.25f; });

    // Loop section: the sound after its end is never heard, and its start is on time each time
    {
        Project& p = b.fresh();
        b.audioTrack(p, QStringLiteral("Tick"), tick, 4);
        for (const double bpm : { 120.0, 133.0 }) {
            p.bpm = bpm;
            const double bar = 4 * 60.0 / bpm * RATE;
            const auto at = peaks(b.play(int(bar * 3 + 2000)), 0.1f);
            bool ok = at.size() == 4;
            for (size_t i = 0; i < at.size(); ++i) ok &= std::abs(at[i] - (1000 + double(i) * bar)) <= 2.0 + double(i);
            b.check(ok, bpm > 120 ? "audio clips loop on time (133 BPM)" : "audio clips loop on time (120 BPM)");
        }
    }
    // Every sample of a file is played once, whatever the tempo
    {
        Project& p = b.fresh();
        const QString ramp = b.sound(QStringLiteral("ramp.wav"), 96000, [](int i) { return float(i) / 96000.f; });
        b.audioTrack(p, QStringLiteral("Ramp"), ramp, 4);
        bool ok = true;
        for (const double bpm : { 90.0, 121.37, 174.0 }) {
            p.bpm = bpm;
            const Stereo x = b.play(48000);
            for (size_t i = 1000; i < 48000; ++i) ok &= std::abs(x[i] - x[i - 1] - 1.f / 96000.f) < 2e-6f;
        }
        b.check(ok, "no sample of a clip is doubled or skipped");
    }
    // Solo
    {
        Project& p = b.fresh();
        const int one = b.audioTrack(p, QStringLiteral("One"), flat), two = b.audioTrack(p, QStringLiteral("Two"), flat);
        const int group = b.bus(p, QStringLiteral("Group")), echo = b.bus(p, QStringLiteral("Echo"));
        p.track(one)->output = group;
        p.track(two)->sends.push_back({ echo, 0.5f });
        const auto heard = [&] { return level(b.play(9600), 4800, 9600); };
        const auto solo = [&](int id) { for (auto& t : p.tracks) t.solo = t.id == id; };
        b.check(std::abs(heard() - 0.625f) < 1e-3f, "tracks, a bus and a send add up");
        solo(one);
        b.check(std::abs(heard() - 0.25f) < 1e-3f, "solo on a track that goes through a bus");
        solo(group);
        b.check(std::abs(heard() - 0.25f) < 1e-3f, "solo on a bus plays the tracks that go through it");
        solo(echo);
        b.check(std::abs(heard() - 0.125f) < 1e-3f, "solo on a send bus plays only what is sent to it");
        solo(two);
        b.check(std::abs(heard() - 0.375f) < 1e-3f, "solo on a track keeps its sends");
    }
    // A track that is not heard, and what it drives
    {
        Project& p = b.fresh();
        const QString half = b.sound(QStringLiteral("half.wav"), 96000, [](int i) { return i < 48000 ? 0.5f * float(std::sin(i * 2 * M_PI * 1000 / RATE)) : 0.f; });
        const int pad = b.audioTrack(p, QStringLiteral("Pad"), flat), ghost = b.audioTrack(p, QStringLiteral("Ghost"), half);
        p.track(ghost)->output = NO_OUTPUT;
        EffectSlot e;
        e.uid = p.newId();
        e.type = effectForFeature(QStringLiteral("effect:Noise Gate"));
        e.params = defaultValues(effectParams(e.type));
        const int key = sidechainParam(e.type);
        b.check(key >= 0, "a plugin of its own asks for a sidechain");
        if (key >= 0) {
            e.params[size_t(key)] = float(p.trackNumber(ghost));
            p.track(pad)->effects = { e };
            const Stereo x = b.play(96000);
            b.check(std::abs(level(x, 24000, 47000) - 0.25f) < 1e-3f && level(x, 90000, 96000) < 1e-3f, "a track that is not heard opens the gate of another one");
            p.moveTrack(ghost, pad);
            b.check(int(p.track(pad)->effects[0].params[size_t(key)]) == p.trackNumber(ghost), "its number is followed when tracks move");
            p.track(ghost)->solo = true;
            b.check(std::abs(level(b.play(48000), 24000, 47000) - 0.5f) < 1e-3f, "solo lets one listen to it");
            p.track(ghost)->solo = false;
            Project back;
            back.fromJson(p.toJson());
            b.check(back.track(ghost)->output == NO_OUTPUT, "and it is saved");
        }
    }
    // A row of 12 steps against the bar: heard every 12 steps, and back together after 3 bars
    {
        Project& p = b.fresh();
        const QString hit = b.sound(QStringLiteral("hit.wav"), 2000, [](int i) { return i < 200 ? 0.8f : 0.f; });
        const int row = p.addTrack(TrackKind::Instrument, InstrumentType::Sampler, QStringLiteral("Row")).id;
        const int other = p.addTrack(TrackKind::Instrument, InstrumentType::Sampler, QStringLiteral("Other")).id;
        for (const int t : { row, other }) { p.track(t)->params = defaultValues(instrumentParams(InstrumentType::Sampler)); p.track(t)->volume = Bench::unity(); }
        p.track(row)->samplePath = hit;
        const int clip = p.addNoteClip(row, 0, TICKS_PER_BAR).id;
        p.addNoteClip(other, 0, TICKS_PER_BAR);
        Pattern& pat = *p.pattern(p.clip(clip)->patternId);
        Note first, last;
        last.start = 14 * TICKS_PER_STEP;
        pat.notes = { first, last };
        steps::setLength(pat, 12);
        b.check(pat.notes.size() == 2 && section::barsToMeet(p) == 3, "rows of 12 and 16 steps meet after 3 bars");
        section::extend(p, 3);
        b.check(p.loopEnd == 3 * TICKS_PER_BAR && p.clip(clip)->length == 3 * TICKS_PER_BAR, "the section is extended to there");
        const auto at = peaks(b.play(2 * 288000), 0.05f);
        std::vector<int> hits;
        for (const int i : at) if (hits.empty() || i - hits.back() > 3000) hits.push_back(i);
        bool ok = hits.size() == 8;
        for (size_t i = 0; i < hits.size(); ++i) ok &= std::abs(hits[i] - hits[0] - int(i) * 72000) < 150;
        b.check(ok, "a row with its own length turns around the others, and loops with them");
        steps::shift(pat, 1);
        b.check(pat.notes[0].start == TICKS_PER_STEP && pat.notes[1].start == 14 * TICKS_PER_STEP, "steps that are out of the row are left alone");
        steps::setLength(pat, 16);
        b.check(pat.notes.size() == 2 && pat.length == TICKS_PER_BAR, "and come back with a longer row");
        steps::setLength(pat, 40);
        b.check(pat.notes.size() == 5 && pat.length == 40 * TICKS_PER_STEP, "a row that grows goes on with its repeats");
    }
    // Moves of the mixer make no click
    {
        Project& p = b.fresh();
        const int one = b.audioTrack(p, QStringLiteral("One"), flat, 4);
        p.loopEnd = 4 * TICKS_PER_BAR;
        b.start();
        b.listen(9600);
        const auto change = [&](const std::function<void(Track&)>& fn, float expected) {
            { auto g = p.lock(); fn(*p.track(one)); }
            const Stereo x = b.listen(4800);
            return biggestStep(x, 0) < 0.01f && std::abs(level(x, 4000, 4800) - expected) < 1e-3f;
        };
        b.check(change([](Track& t) { t.muted = true; }, 0.f) && change([](Track& t) { t.muted = false; }, 0.25f), "mute fades in and out without a click");
        b.check(change([](Track& t) { t.volume *= 0.5f; }, 0.0625f), "a fader that jumps makes no click");
        b.check(change([](Track& t) { t.pan = 1.f; }, 0.f), "pan makes no click");
        b.app.engine().stop();
    }
    // Delay compensation: a track with look-ahead, the same one without, through different paths
    {
        Project& p = b.fresh();
        const int plain = b.audioTrack(p, QStringLiteral("Plain"), tick), late = b.audioTrack(p, QStringLiteral("Late"), tick);
        const int group = b.bus(p, QStringLiteral("Group"));
        b.addLimiter(p, *p.track(late));
        p.track(late)->output = group;
        b.addLimiter(p, *p.track(group));
        p.track(plain)->sends.push_back({ group, 0.5f });
        const auto at = peaks(b.play(20000), 0.05f);
        b.check(at.size() == 1, "tracks with and without look-ahead are heard together");
        if (at.size() != 1) for (const int i : at) fprintf(stderr, "     at %d\n", i);

        b.addLimiter(p, p.master);
        b.app.notifyChanged(true);
        AudioEngine::ExportOptions opt;
        opt.wavPath = b.dir.filePath(QStringLiteral("song.wav"));
        opt.stemsDir = b.dir.filePath(QStringLiteral("stems"));
        opt.bits = 32;
        QString err;
        bool ok = b.app.engine().exportSong(opt, nullptr, &err);
        const auto position = [&](const QString& path) {
            const SamplePtr s = SampleCache::decodeFile(path, RATE);
            if (!s || s->frames() != 96000 + 2 * RATE) return -1;
            const auto found = peaks(s->left, 0.05f);
            return found.size() == 1 ? found.front() : -1;
        };
        ok &= position(opt.wavPath) == 1000;
        b.check(ok, "an export starts on time, without the delay of the plugins");
        const QStringList stems = QDir(opt.stemsDir).entryList(QDir::Files);
        ok = stems.size() == 3;
        for (const QString& s : stems) ok &= position(QDir(opt.stemsDir).filePath(s)) == 1000;
        b.check(ok, "stems line up with each other");
    }
    // Automation: shapes, and parameters that come back to their resting value
    {
        using namespace automation;
        std::vector<AutoPoint> line { { 0, 0.f, 0.6f }, { 400, 1.f, 0.f, true }, { 800, 0.2f } };
        b.check(valueAt(line, 0) == 0.f && valueAt(line, 200) < 0.3f && valueAt(line, 799) == 1.f && std::abs(valueAt(line, 900) - 0.2f) < 1e-6f, "automation curves and steps");
        bool ok = true;
        for (const float middle : { 0.1f, 0.5f, 0.8f }) ok &= std::abs(bend(0.5f, curveThrough(middle)) - middle) < 1e-3f;
        b.check(ok, "a bend passes where it was dragged");
        auto left = line, right = line;
        split(left, right, 130);
        ok = left.back().tick == 130 && right.front().tick == 130;
        for (int t = 0; t < 900; t += 7) ok &= std::abs(valueAt(t < 130 ? left : right, t) - valueAt(line, t)) < 1e-4f;
        b.check(ok, "a clip that is cut keeps its curve");

        Project& p = b.fresh();
        b.audioTrack(p, QStringLiteral("One"), flat, 4);
        p.loopEnd = 4 * TICKS_PER_BAR;
        Clip c;                                 // a fade-out of the master in the second bar
        c.id = p.newId();
        c.type = ClipType::Automation;
        c.track = MASTER_ID;
        c.paramId = QStringLiteral("tr/0/vol");
        c.start = c.length = TICKS_PER_BAR;
        c.points = { { 0, p.master.volume }, { TICKS_PER_BAR, 0.f } };
        {
            Project q;
            q.clips.push_back(c);
            q.clips.back().points = line;
            Project back;
            back.fromJson(q.toJson());
            const auto& x = back.clips.front().points;
            b.check(x.size() == 3 && std::abs(x[0].curve - 0.6f) < 1e-6f && !x[0].hold && x[1].hold && x[2].curve == 0.f && !x[2].hold, "automation shapes are saved");
        }
        p.clips.push_back(c);
        b.start();
        const Stereo first = b.listen(96000), fade = b.listen(96000), after = b.listen(48000);
        b.check(std::abs(level(first, 4000, 96000) - 0.25f) < 1e-3f && level(fade, 90000, 96000) < 0.01f && level(after, 0, 48000) < 1e-3f, "a fade-out lasts after its clip");
        b.check(biggestStep(fade, 0) < 1e-3f, "automation of a fader is smooth");
        Project saved;
        { auto g = p.lock(); saved.fromJson(p.toJson()); }
        b.check(saved.master.volume == Bench::unity() && p.master.volume < 0.01f, "saving while playing keeps the mixer settings");
        b.check(saved.master.automation == QStringList(c.paramId), "automation of the master has its lane");
        b.app.engine().stop();
        b.check(p.master.volume == Bench::unity(), "stopping gives the faders back");
        b.check(level(b.play(9600), 4000, 9600) > 0.24f, "a song that faded out plays again from the start");
        p.clips.back().muted = true;
        b.start();
        b.listen(96000);
        b.check(level(b.listen(96000), 90000, 96000) > 0.24f, "a muted automation clip does nothing");
        b.app.engine().stop();
    }
    // Two sounds with the same name and the same size stay two sounds in the project folder
    {
        QDir(b.dir.path()).mkpath(QStringLiteral("a"));
        QDir(b.dir.path()).mkpath(QStringLiteral("b"));
        const QString x = b.sound(QStringLiteral("a/Kick.wav"), 1000, [](int) { return 0.1f; });
        const QString y = b.sound(QStringLiteral("b/Kick.wav"), 1000, [](int) { return 0.2f; });
        Project p;
        b.audioTrack(p, QStringLiteral("A"), x);
        b.audioTrack(p, QStringLiteral("B"), y);
        const QString folder = b.dir.filePath(QStringLiteral("project"));
        ProjectStore::collectSamples(p, folder);
        const QStringList files = p.referencedFiles();
        b.check(files.size() == 2 && files[0] != files[1] && files[1].startsWith(folder), "sounds with the same name are not mixed up");
        const QString path = folder + QStringLiteral("/Project.hstudio");
        QString err;
        b.check(p.save(path, &err) && p.save(path, &err) && Project().load(path, &err), "a project is saved over itself");
        b.check(!p.save(b.dir.filePath(QStringLiteral("missing/Project.hstudio")), &err) && !err.isEmpty(), "a save that fails says so");
    }
    fprintf(stderr, b.failures ? "SELFTEST FAILED\n" : "SELFTEST OK\n");
    b.app.engine().shutdown();
    return b.failures;
}

} // namespace halfstar
