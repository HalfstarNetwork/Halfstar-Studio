// Listens to the engine with a ruler: clips made of single samples and of constant levels show
// exactly when things are heard, how loud, and whether a change makes a click.
#include "EngineSelfTest.h"
#include "core/Chains.h"
#include "core/Masking.h"
#include "core/Finish.h"
#include "core/MixCheck.h"
#include "core/RoughMix.h"
#include "quick/SpectrumAnalyser.h"
#include "core/App.h"
#include "core/TrackFiles.h"
#include "quick/Controllers.h"
#include "core/Arranging.h"
#include "core/AudioCuts.h"
#include "core/Automation.h"
#include "core/Bounce.h"
#include "core/ClipEditing.h"
#include "core/Freeze.h"
#include "core/Mixes.h"
#include "quick/ArrangementView.h"
#include "quick/PianoRollView.h"
#include "quick/SequencerView.h"
#include "core/Modulation.h"
#include "core/Pads.h"
#include "core/PluginOutputs.h"
#include "core/PluginManager.h"
#include "core/ProjectFiles.h"
#include "core/ProjectStore.h"
#include "core/Section.h"
#include "core/StepTools.h"
#include "core/Sampling.h"
#include "core/Takes.h"
#include "core/Turns.h"
#include "core/Warp.h"
#include "quick/ClipController.h"
#include "quick/MixesController.h"
#include "quick/ReferenceController.h"
#include "quick/SpectrumAnalyser.h"
#include "quick/SongPreview.h"
#include "core/Beats.h"
#include "quick/ClipController.h"
#include "ui/TrackActions.h"
#include "WaveMeter.h"

#include <QFile>
#include <QImage>
#include <QJsonDocument>
#include <QPainter>
#include <QJsonObject>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QTimer>
#include <QSettings>
#include <QTemporaryDir>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <QThread>
#include <array>
#include <cmath>
#include <random>
#include <cstdio>
#include <set>
#include <string>
#include <thread>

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
    // Throws: a send that automation opens for one beat
    {
        Project& p = b.fresh();
        const int voice = b.audioTrack(p, QStringLiteral("Voice"), flat), echo = b.bus(p, QStringLiteral("Echo"));
        p.track(voice)->output = NO_OUTPUT;
        MixerController mixer;
        b.app.notifyChanged(true);
        b.app.selectTrack(voice);
        mixer.addSend(echo);
        b.check(mixer.sends().size() == 1, "a new send is in the Mixer at once");
        const QString param = QStringLiteral("tr/%1/send/%2").arg(voice).arg(echo);
        *resolveParam(p, param).value = 0;
        const int clip = b.app.createAutomation(param);
        p.clip(clip)->start = 0;
        p.clip(clip)->length = TICKS_PER_BAR;
        p.clip(clip)->points = { { 0, 0 }, { 191, 0 }, { 192, 1 }, { 288, 1 }, { 289, 0 } };
        const Stereo x = b.play(96000);
        b.check(level(x, 1000, 47000) < 1e-5f && std::abs(level(x, 49000, 71000) - 0.25f) < 1e-3f && level(x, 74000, 95000) < 1e-5f, "one beat goes to the echo, and nothing else");
        // Kept for another song, where the bus has another number
        Project other;
        modulation::addLfo(p, param);
        trackfiles::add(other, p);
        b.check(other.lfos.size() == 1 && other.lfos[0].param != param && resolveParam(other, other.lfos[0].param).valid(), "what moves a send follows it to another song");
        mixer.removeSend(echo);
        b.check(mixer.sends().isEmpty() && !p.clip(clip) && p.lfos.empty() && !p.track(voice)->automation.contains(param), "a send leaves with what moves it");
        b.app.undo();
        b.check(resolveParam(p, param).valid() && p.clip(clip), "and comes back with it");
        p.removeTrack(echo);
        b.check(!p.clip(clip) && p.track(voice)->sends.empty(), "so does the bus");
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
        const QString hit = b.sound(QStringLiteral("row.wav"), 2000, [](int i) { return i < 200 ? 0.8f : 0.f; });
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
    // A copy with the voice of the producer: the clean one is as it was, and so is the rest of the other
    {
        Project& p = b.fresh();
        const QString music = b.sound(QStringLiteral("tag-music.wav"), 12 * 96000, [](int i) { return float(0.6 * std::sin(double(i) * 0.03)); });
        const QString voice = b.sound(QStringLiteral("tag-voice.wav"), 24000, [](int i) { return float(0.05 * std::sin(double(i) * 0.2)); });
        b.audioTrack(p, QStringLiteral("Music"), music, 12);
        AudioEngine::ExportOptions opt;
        opt.wavPath = b.dir.filePath(QStringLiteral("clean.wav"));
        opt.bits = 32;
        QString err;
        bool ok = b.app.engine().exportSong(opt, nullptr, &err);
        const SamplePtr alone = SampleCache::decodeFile(opt.wavPath, RATE);
        opt.wavPath = b.dir.filePath(QStringLiteral("My beat.v2.wav"));
        opt.voiceTag = voice;
        opt.tagEvery = 4;
        ok &= b.app.engine().exportSong(opt, nullptr, &err);
        const SamplePtr clean = SampleCache::decodeFile(opt.wavPath, RATE), tagged = SampleCache::decodeFile(b.dir.filePath(QStringLiteral("My beat.v2 (tagged).wav")), RATE);
        ok &= alone && clean && tagged && alone->left == clean->left && tagged->frames() == clean->frames();
        b.check(ok, "an export with a voice tag is a second file, and the first one is clean");
        if (ok) {
            float loudest = 0;
            std::set<int> bars;         // where the two are not the same
            for (int i = 0; i < clean->frames(); ++i) {
                loudest = std::max(loudest, std::abs(tagged->left[size_t(i)]));
                if (tagged->left[size_t(i)] != clean->left[size_t(i)]) bars.insert((i + 4800) / 96000);
            }
            b.check(bars == std::set<int>({ 0, 4, 8 }) && loudest <= 0.891f, "the voice is heard every four bars, and nothing else is changed");
        }
    }
    // Tracks a little before or after the others: 480 samples are 10 milliseconds
    {
        Project& p = b.fresh();
        const int plain = b.audioTrack(p, QStringLiteral("Plain"), tick), moved = b.audioTrack(p, QStringLiteral("Moved"), tick);
        p.track(moved)->volume = 0.5f * Bench::unity();
        MixerController mixer;
        b.app.notifyChanged(true);
        b.app.selectTrack(moved);
        mixer.setDelay(10, true);
        b.check(mixer.delay() == 10 && peaks(b.play(20000), 0.05f) == std::vector<int> { 1000, 1480 }, "a track after the others");
        mixer.setDelay(-10, true);
        b.check(peaks(b.play(20000), 0.05f) == std::vector<int> { 1000, 1480 }, "a track before the others, that wait for it");
        b.addLimiter(p, *p.track(moved));
        b.addLimiter(p, p.master);
        b.app.notifyChanged(true);
        bool ok = true;
        for (const float ms : { -10.f, 10.f }) {
            p.track(moved)->delay = ms;
            AudioEngine::ExportOptions opt;
            opt.wavPath = b.dir.filePath(QStringLiteral("early.wav"));
            opt.stemsDir = b.dir.filePath(QStringLiteral("early%1").arg(ms));
            opt.bits = 32;
            QString err;
            ok &= b.app.engine().exportSong(opt, nullptr, &err);
            const auto places = [&](const QString& path) { const SamplePtr s = SampleCache::decodeFile(path, RATE); return s && s->frames() == 96000 + 2 * RATE ? peaks(s->left, 0.05f) : std::vector<int>(); };
            const int there = ms < 0 ? 520 : 1480;
            ok &= places(opt.wavPath) == std::vector<int> { std::min(1000, there), std::max(1000, there) };
            const QDir stems(opt.stemsDir);
            const QStringList files = stems.entryList(QDir::Files);
            ok &= files.size() == 2 && places(stems.filePath(files.value(0))) == std::vector<int> { 1000 } && places(stems.filePath(files.value(1))) == std::vector<int> { there };
            // What is frozen or bounced is on the grid: the delay stays a setting of the track
            std::vector<float> L, R;
            AudioEngine::ExportOptions one;
            one.track = moved;
            one.trackL = &L;
            one.trackR = &R;
            ok &= b.app.engine().exportSong(one, nullptr, &err) && peaks(L, 0.05f) == std::vector<int> { 1000 };
        }
        b.check(ok, "exports, stems and frozen tracks have it where it should be");
        Project back;
        back.fromJson(p.toJson());
        b.check(back.track(moved)->delay == 10.f && back.track(plain)->delay == 0.f, "it is saved");
        // Turned while the song plays
        const QString hum = b.sound(QStringLiteral("hum.wav"), 4 * 96000, [](int i) { return 0.25f * float(std::sin(i * 6.283185307 * 100 / RATE)); });
        Project& q = b.fresh();
        const int bass = b.audioTrack(q, QStringLiteral("Bass"), hum, 4);
        q.loopEnd = 4 * TICKS_PER_BAR;
        q.track(bass)->delay = 1;
        b.start();
        b.app.selectTrack(bass);
        b.listen(9600);
        Stereo x;
        for (int ms = -40; ms <= 40; ms += 8) { mixer.setDelay(ms, false); const Stereo more = b.listen(960); x.insert(x.end(), more.begin(), more.end()); }
        b.app.engine().stop();
        b.check(biggestStep(x, 0) < 0.012f, "it is turned while the song plays without a click");
    }
    // A track that plays a machine outside the computer
    {
        Project& p = b.fresh();
        const int track = p.addTrack(TrackKind::Instrument, InstrumentType::Sampler, QStringLiteral("Outside")).id, late = b.audioTrack(p, QStringLiteral("Late"), tick);
        p.track(track)->samplePath = tick;
        p.track(track)->machine = QStringLiteral("Synth");
        p.track(track)->machineChannel = 3;
        const int clip = p.addNoteClip(track, 0, TICKS_PER_BAR).id;
        for (int i = 0; i < 4; ++i) { Note n; n.start = i * PPQ; n.length = 24; n.key = 60 + i; n.velocity = 0.5f; p.pattern(p.clip(clip)->patternId)->notes.push_back(n); }
        p.track(late)->muted = true;
        AudioEngine& e = b.app.engine();
        b.app.notifyChanged(true);
        MachineFeed& feed = e.machines();
        feed.listen(true);
        struct Got { std::vector<MachineEvent> ons, offs; int silences = 0; };
        const auto play = [&](int samples) {
            b.listen(BLOCK);
            MachineEvent m;
            while (feed.pop(m)) {}
            const Stereo x = b.play(samples);
            Got got;
            while (feed.pop(m)) {
                if (m.kind == MachineEvent::On) got.ons.push_back(m);
                else if (m.kind == MachineEvent::Off) got.offs.push_back(m);
                else if (m.kind == MachineEvent::Silence) ++got.silences;
            }
            return std::pair(got, level(x, 0, size_t(samples)));
        };
        const auto [first, heard] = play(96000);
        bool right = first.ons.size() >= 4 && first.offs.size() >= 4 && first.silences > 0 && heard == 0;
        for (int i = 0; right && i < 4; ++i) {
            right &= first.ons[size_t(i)].key == 60 + i && std::abs(first.ons[size_t(i)].at - first.ons[0].at - i * 0.5) < 1e-4 && std::abs(first.offs[size_t(i)].at - first.ons[size_t(i)].at - 0.125) < 1e-4;
            right &= first.ons[size_t(i)].tag == first.offs[size_t(i)].tag;
        }
        b.check(right, "a machine gets the notes of its track, and the instrument is silent");
        p.track(track)->muted = true;
        b.check(play(48000).first.ons.empty(), "a muted track does not play its machine");
        p.track(track)->muted = false;
        AudioEngine::ExportOptions opt;
        opt.wavPath = b.dir.filePath(QStringLiteral("outside.wav"));
        QString err;
        MachineEvent m;
        while (feed.pop(m)) {}
        e.exportSong(opt, nullptr, &err);
        int sent = 0;
        while (feed.pop(m)) sent += m.kind == MachineEvent::On;
        feed.listen(false);
        Project back;
        back.fromJson(p.toJson());
        b.check(sent == 0 && back.track(track)->machine == QStringLiteral("Synth") && back.track(track)->machineChannel == 3, "nor does an export, and the machine is saved");
        p.track(track)->machine.clear();
        b.check(level(b.play(48000), 0, 48000) > 0, "its instrument is heard again without it");
    }
    // Sends taken before the fader
    {
        Project& p = b.fresh();
        const int voice = b.audioTrack(p, QStringLiteral("Voice"), flat), room = b.bus(p, QStringLiteral("Room"));
        p.track(voice)->sends.push_back({ room, 0.5f });
        p.track(voice)->volume = 0;
        MixerController mixer;
        b.app.notifyChanged(true);
        b.app.selectTrack(voice);
        const auto heard = [&] { return level(b.play(9600), 4800, 9600); };
        const float after = heard();
        mixer.setSendBeforeFader(room, true);
        const float before = heard();
        p.track(voice)->muted = true;
        const float muted = heard();
        p.track(voice)->muted = false;
        b.check(after < 1e-5f && std::abs(before - 0.125f) < 1e-3f, "a send before the fader is heard with the fader down");
        b.check(muted < 1e-5f, "a mute silences it");
        Project back;
        back.fromJson(p.toJson());
        b.check(back.track(voice)->sends.size() == 1 && back.track(voice)->sends[0].pre, "it is saved as well");
        // With the direct sound, through a track that is late
        p.track(voice)->volume = Bench::unity();
        for (Clip& c : p.clips) c.audioPath = tick;
        b.addLimiter(p, *p.track(voice));
        const int late = b.audioTrack(p, QStringLiteral("Late"), tick);
        b.addLimiter(p, *p.track(late));
        b.addLimiter(p, *p.track(late));
        p.track(late)->output = room;
        b.app.notifyChanged(true);
        b.listen(9600);     // the end of what was heard before
        b.check(peaks(b.play(20000), 0.05f).size() == 1, "it is in time with the rest");
    }
    // Notes with a chance: about as often as asked, not always the same ones, never a stuck note
    {
        Project& p = b.fresh();
        const int track = p.addTrack(TrackKind::Instrument, InstrumentType::Sampler, QStringLiteral("Hat")).id;
        p.track(track)->volume = Bench::unity();
        p.track(track)->samplePath = b.sound(QStringLiteral("hat.wav"), 100, [](int i) { return i == 50 ? 0.5f : 0.f; });
        const int clip = p.addNoteClip(track, 0, TICKS_PER_BAR).id;
        for (int i = 0; i < 16; ++i) { Note n; n.start = i * TICKS_PER_STEP; n.velocity = 1.f; n.chance = i % 4 ? 0.5f : 1.f; p.pattern(p.clip(clip)->patternId)->notes.push_back(n); }
        const auto hits = peaks(b.play(20 * 96000), 0.2f);
        std::vector<std::string> bars(20);
        int onBeat = 0;
        for (const int at : hits) {
            const int step = int(std::lround((at - 50) / 6000.0));
            if (step % 4 == 0) ++onBeat;
            else if (step < 320) bars[size_t(step / 16)] += char('a' + step % 16);
        }
        const int others = int(hits.size()) - onBeat;
        std::set<std::string> different(bars.begin(), bars.end());
        b.check(onBeat == 80 && others > 90 && others < 150, "notes play as often as their chance");
        b.check(different.size() > 15, "each repeat of a loop is drawn again");
        Project back;
        back.fromJson(p.toJson());
        b.check(back.patterns.front().notes[1].chance == 0.5f && back.patterns.front().notes[0].chance == 1.f, "chances are saved");
        for (Note& n : p.pattern(p.clip(clip)->patternId)->notes) { n.mute = n.start % PPQ != 0; n.chance = 1.f; }
        b.check(peaks(b.play(96000), 0.2f).size() == 4, "muted notes are not heard");
    }
    // The pan and the tuning of a note, with every instrument
    {
        Project& p = b.fresh();
        const int track = p.addTrack(TrackKind::Instrument, InstrumentType::Sampler, QStringLiteral("Tune")).id;
        const QString tone = b.sound(QStringLiteral("tuned.wav"), 48000, [](int i) { return 0.4f * float(std::sin(i * 6.283185307 * 261.63 / RATE) * std::exp(-i / 24000.0)); });
        Note n;
        n.length = 2 * PPQ;
        const int clip = p.addNoteClip(track, 0, TICKS_PER_BAR).id;
        const auto render = [&](int key, float fine, float pan) {
            n.key = key;
            n.fine = fine;
            n.pan = pan;
            p.pattern(p.clip(clip)->patternId)->notes = { n };
            AudioEngine::ExportOptions opt;
            opt.wavPath = b.dir.filePath(QStringLiteral("note.wav"));
            opt.bits = 32;
            opt.tailSeconds = 0;
            QString err;
            b.app.engine().exportSong(opt, nullptr, &err);
            return SampleCache::decodeFile(opt.wavPath, RATE);
        };
        const auto power = [](const std::vector<float>& x) { double s = 0; for (int i = 0; i < 40000 && i < int(x.size()); ++i) s += double(x[size_t(i)]) * x[size_t(i)]; return s; };
        const auto alike = [&](const std::vector<float>& x, const std::vector<float>& y) { double s = 0; for (int i = 0; i < 40000; ++i) s += double(x[size_t(i)]) * y[size_t(i)]; return s / std::sqrt(power(x) * power(y) + 1e-20); };
        std::vector<InstrumentType> all { InstrumentType::Sampler };
        for (const auto t : nativeInstruments()) all.push_back(t);
        QStringList wrongPan, wrongTune;
        for (const InstrumentType type : all) {
            const QString name = instrumentName(type);
            {
                auto g = p.lock();
                Track& t = *p.track(track);
                t.type = type;
                t.params = initialParams(type);
                t.samplePath = type == InstrumentType::Sampler ? tone : QString();
                ++p.structureVersion;
            }
            b.app.notifyChanged(true);
            const SamplePtr right = render(60, 0, 1);
            // They play through one loudspeaker
            const bool one = name == QStringLiteral("Organ") || name == QStringLiteral("Keys");
            if (!right || power(right->right) < 1e-3 || (!one && power(right->left) > power(right->right) * 1e-3)) wrongPan << name;
            const SamplePtr higher = render(60, 100, 0), next = render(61, 0, 0), same = render(60, 0, 0);
            const double close = alike(higher->left, next->left), apart = alike(same->left, higher->left);
            const bool drawn = name == QStringLiteral("Granular") || name == QStringLiteral("Drum");      // by chance, or not in key
            if (name == QStringLiteral("Organ") ? close > 0.9 : apart > 0.9 || (!drawn && close < 0.9)) wrongTune << QStringLiteral("%1 (%2, %3)").arg(name).arg(close).arg(apart);
        }
        b.check(all.size() > 9 && wrongPan.isEmpty(), qPrintable(QStringLiteral("each note has its own place, with every instrument %1").arg(wrongPan.join(QStringLiteral(", ")))));
        b.check(wrongTune.isEmpty(), qPrintable(QStringLiteral("and its own tuning %1").arg(wrongTune.join(QStringLiteral(", ")))));
        n.pan = -0.5f;
        n.fine = 12;
        p.pattern(p.clip(clip)->patternId)->notes = { n };
        Project back;
        back.fromJson(p.toJson());
        b.check(back.patterns.front().notes.front() == n, "they are saved");
    }
    // Notes that wait for their turn, as the pattern repeats
    {
        Project& p = b.fresh();
        const int track = p.addTrack(TrackKind::Instrument, InstrumentType::Sampler, QStringLiteral("Hat")).id;
        p.track(track)->volume = Bench::unity();
        p.track(track)->samplePath = b.sound(QStringLiteral("turn.wav"), 100, [](int i) { return i == 50 ? 0.5f : 0.f; });
        const int clip = p.addNoteClip(track, 0, TICKS_PER_BAR).id, pattern = p.clip(clip)->patternId;
        const turns::Turn wanted[] = { { 2, 1 }, { 4, 4 }, { 0, 1 }, { 0, 2 } };
        for (int i = 0; i < 4; ++i) { Note n; n.start = i * PPQ; n.velocity = 1.f; turns::set(n, wanted[i]); p.pattern(pattern)->notes.push_back(n); }
        // What is heard in each bar, one letter for each note
        const auto bars = [](const Stereo& x, int count) {
            QStringList out;
            for (int i = 0; i < count; ++i) out << QString();
            for (const int at : peaks(x, 0.2f)) if (const int beat = int(std::lround((at - 50) / 24000.0)); beat < 4 * count) out[beat / 4] += QChar('a' + beat % 4);
            return out.join(QLatin1Char(' '));
        };
        const QString eight = QStringLiteral("ac d ad bd ad d ad bd");
        const QString looped = bars(b.play(8 * 96000), 8);
        b.check(looped == eight, "notes wait for their turn while the section loops");
        b.check(bars(b.play(2 * 96000), 2) == QStringLiteral("ac d"), "and count from the beginning each time the song plays");
        p.clip(clip)->length = 4 * TICKS_PER_BAR;
        p.loopEnd = 4 * TICKS_PER_BAR;
        b.check(bars(b.play(8 * 96000), 8) == eight, "a longer clip gives the same");
        // Linked copies, and a clip that was cut in the middle of a bar
        const auto exported = [&](int count) {
            AudioEngine::ExportOptions opt;
            opt.wavPath = b.dir.filePath(QStringLiteral("turns.wav"));
            QString err;
            b.app.notifyChanged(true);
            b.app.engine().exportSong(opt, nullptr, &err);
            const SamplePtr s = SampleCache::decodeFile(opt.wavPath, RATE);
            return s ? bars(s->left, count) : QString();
        };
        p.clip(clip)->length = TICKS_PER_BAR;
        for (int i = 1; i < 8; ++i) p.duplicateClip(clip, i * TICKS_PER_BAR);
        b.check(exported(8) == eight, "linked copies that follow each other count together");
        p.clips.resize(1);
        p.clip(clip)->length = 8 * TICKS_PER_BAR;
        const int half = p.duplicateClip(clip, 0).id;
        for (const int cut : { 3 * TICKS_PER_BAR, 3 * TICKS_PER_BAR + 2 * PPQ, 2 * PPQ }) {
            p.clip(clip)->length = cut;
            Clip& rest = *p.clip(half);
            rest.start = rest.offset = cut;
            rest.length = 8 * TICKS_PER_BAR - cut;
            b.check(exported(8) == eight, "so do the two parts of a clip that was cut");
        }
        p.removeClip(half);
        p.clip(clip)->start = 2 * TICKS_PER_BAR;
        p.clip(clip)->length = 4 * TICKS_PER_BAR;
        b.check(exported(6) == QStringLiteral("  ac d ad bd"), "a clip after a silence begins its own count");
        QString written;
        for (const Note& n : arranging::songNotes(p, track)) written += QString::number(n.start / TICKS_PER_BAR) + QChar('a' + n.start % TICKS_PER_BAR / PPQ);
        b.check(written == QStringLiteral("2a2c3d4a4d5b5d"), "MIDI files and other studios get the notes that are heard");
        Project back;
        back.fromJson(p.toJson());
        b.check(back.patterns.front().notes == p.pattern(pattern)->notes, "turns are saved");
        p.clip(clip)->start = 0;
        section::unroll(*p.pattern(pattern), 4 * TICKS_PER_BAR);
        b.check(exported(4) == QStringLiteral("ac d ad bd") && p.pattern(pattern)->length == 4 * TICKS_PER_BAR, "repeats that are written out sound the same");
    }
    // A reference song: heard instead of the mix, as loud as it, and never exported
    {
        Project& p = b.fresh();
        const auto sine = [](double hz, float gain) { return [=](int i) { return gain * float(std::sin(i * 6.283185307 * hz / RATE)); }; };
        b.audioTrack(p, QStringLiteral("Mix"), b.sound(QStringLiteral("mix.wav"), 8 * 48000, sine(1000, 0.1f)), 4);
        p.loopEnd = 4 * TICKS_PER_BAR;
        p.reference = b.sound(QStringLiteral("record.wav"), 4 * 48000, sine(1000, 0.4f));
        const auto m = ReferenceController::measure(p.reference);
        b.check(m.sample && std::abs(m.lufs + 8.f) < 0.5f && std::abs(m.peak - 0.4f) < 0.01f && m.tone.size() == size_t(SpectrumAnalyser::BANDS), "a reference song is measured");
        const size_t loudest = size_t(std::max_element(m.tone.begin(), m.tone.end()) - m.tone.begin());
        b.check(SpectrumAnalyser::frequency(double(loudest)) < 1010 && SpectrumAnalyser::frequency(double(loudest) + 1) > 990, "its tone too");
        auto& e = b.app.engine();
        e.matchReference(true);
        b.start();
        e.setReference(m.sample, m.lufs, m.peak);
        const Stereo own = b.listen(3 * 48000);
        e.hearReference(true);
        const Stereo same = b.listen(48000);
        e.matchReference(false);
        const Stereo loud = b.listen(48000);
        e.hearReference(false);
        const Stereo again = b.listen(24000);
        b.check(std::abs(level(own, 96000, 144000) - 0.1f) < 0.01f && std::abs(level(same, 24000, 48000) - 0.1f) < 0.015f, "it is as loud as the mix");
        b.check(std::abs(level(loud, 30000, 48000) - 0.4f) < 0.02f && std::abs(level(again, 1000, 24000) - 0.1f) < 0.01f, "or as it is, and the mix comes back");
        b.check(biggestStep(same, 0) < 0.03f && biggestStep(again, 0) < 0.08f, "without a click");
        e.stop();
        e.hearReference(true);
        AudioEngine::ExportOptions o;
        o.wavPath = b.dir.filePath(QStringLiteral("compared.wav"));
        QString err;
        b.check(e.exportSong(o, nullptr, &err), "export with a reference");
        const SamplePtr file = SampleCache::decodeFile(o.wavPath, RATE);
        b.check(file && std::abs(level(file->left, 0, 96000) - 0.1f) < 0.01f, "it is not in the export");
        Project saved;
        b.check(saved.fromJson(p.toJson()) && saved.reference == p.reference && !p.referencedFiles().contains(p.reference), "the project remembers it, and does not take it along");
        e.hearReference(false);
        e.setReference(nullptr, 0, 1);
    }
    // Clips launched by hand
    {
        Project& p = b.fresh();
        auto& e = b.app.engine();
        const QString hit = b.sound(QStringLiteral("live hit.wav"), 100, [](int i) { return i == 50 ? 0.5f : 0.f; });
        const auto drum = [&](const QString& name, float level, int every) {
            const int id = p.addTrack(TrackKind::Instrument, InstrumentType::Sampler, name).id;
            p.track(id)->volume = Bench::unity();
            p.track(id)->samplePath = hit;
            const int clip = p.addNoteClip(id, 0, 4 * TICKS_PER_BAR, TICKS_PER_BAR).id;
            for (int t = 0; t < TICKS_PER_BAR; t += every) { Note n; n.start = t; n.length = 12; n.velocity = level; p.pattern(p.clip(clip)->patternId)->notes.push_back(n); }
            return std::pair(id, clip);
        };
        const auto kick = drum(QStringLiteral("Kick"), 1.f, PPQ), hat = drum(QStringLiteral("Hat"), 0.5f, PPQ);
        // An offbeat of its own, one bar later in the song
        p.clip(hat.second)->start = 4 * TICKS_PER_BAR;
        for (Note& n : p.pattern(p.clip(hat.second)->patternId)->notes) n.start += PPQ / 2;
        const auto scenes = live::scenes(p);
        b.check(scenes.size() == 2 && live::clipIn(p, kick.first, scenes[0]) == kick.second && !live::clipIn(p, kick.first, scenes[1]) && live::clipIn(p, hat.first, scenes[1]) == hat.second, "a scene for each part of the song");
        b.app.notifyChanged(true);
        e.prepareOffline(RATE);
        e.setPosition(0);
        e.launch({ { kick.first, kick.second } }, TICKS_PER_BAR);
        Stereo x = b.listen(48000);
        b.check(e.isLive() && e.isPlaying(), "a launch starts the music");
        e.launch({ { hat.first, hat.second } }, TICKS_PER_BAR);
        const Stereo second = b.listen(96000 + 48000);
        x.insert(x.end(), second.begin(), second.end());
        e.launch({ { kick.first, 0 } }, TICKS_PER_BAR);
        const Stereo third = b.listen(3 * 96000);
        x.insert(x.end(), third.begin(), third.end());
        std::vector<int> onBeat, off;
        for (const int at : peaks(x, 0.05f)) { const int in = (at - 50) % 24000; (std::min(in, 24000 - in) < 4 ? onBeat : off).push_back(at); }
        const int frames = int(x.size());
        b.check(onBeat.size() == 8 && onBeat.back() < 2 * 96000, "a clip repeats, and stops on the bar");
        b.check(!off.empty() && std::abs(off.front() - 50 - 96000 - 12000) < 3 && int(off.size()) == (frames - 96000 - 12000 - 50 + 23999) / 24000, "another one starts on the next bar, in time");
        e.stop();
        b.check(!e.isLive(), "stop gives the song back");
        const auto heard = e.heardLive();
        b.check(heard.size() == 2 && heard[0].clip == kick.second && heard[0].from == 0 && heard[0].to == 2 * TICKS_PER_BAR && heard[1].from == TICKS_PER_BAR, "what was played is remembered");
        const int at = live::write(p, heard);
        b.check(at == 8 * TICKS_PER_BAR && p.clips.size() == 4 && p.clips[2].start == at && p.clips[2].length == 2 * TICKS_PER_BAR && p.clips[3].start == at + TICKS_PER_BAR && p.clips[3].patternId == p.clip(hat.second)->patternId, "and written after the song");

        // A sound repeats too; from a song that plays, everything changes on the bar
        Project& q = b.fresh();
        const QString one = b.sound(QStringLiteral("live one.wav"), 96000, [](int i) { return i == 24000 ? 0.5f : 0.f; }), two = b.sound(QStringLiteral("live two.wav"), 96000, [](int i) { return i == 48000 ? 0.25f : 0.f; });
        const int a1 = b.audioTrack(q, QStringLiteral("One"), one), a2 = b.audioTrack(q, QStringLiteral("Two"), two);
        q.clips[1].start = TICKS_PER_BAR;
        q.looping = false;
        b.start();
        Stereo y = b.listen(48000);
        const size_t before = y.size();
        e.launch({ { a1, 0 }, { a2, q.clips[1].id } }, TICKS_PER_BAR);
        const Stereo later = b.listen(4 * 96000);
        y.insert(y.end(), later.begin(), later.end());
        e.leaveLive();
        b.check(e.isPlaying() && !e.isLive() && std::abs(e.positionTicks() - double(before) / 250) < 2, "back to the song, where it was");
        e.stop();
        const auto beats = peaks(y, 0.1f);
        bool right = beats.size() >= 4 && std::abs(beats[0] - 24000) < 2;
        for (size_t i = 1; i < beats.size(); ++i) right &= std::abs(beats[i] - (int(i) * 96000 + 48000)) < 3;
        b.check(right, "a sound repeats, and the song gives way to it");
    }
    // Stretched, shortened or transposed, the hits of a loop stay in their place
    {
        const QString path = b.sound(QStringLiteral("stretch.wav"), 96000, [](int i) { const int k = i % 24000; return k < 400 ? 0.6f * float((i % 101 * 7919 % 101) - 50) / 50.f : 0.f; });
        for (const auto& [ratio, semitones] : { std::pair(1.25, 0.f), { 0.8, 0.f }, { 1.0, 5.f }, { 1.5, -3.f } }) {
            const SamplePtr s = SampleCache::instance().stretched(path, ratio, semitones);
            double most = 0;
            for (int beat = 1; beat < 4; ++beat) {
                const int at = int(beat * 24000 * ratio);
                double sum = 0, weight = 0;
                for (int i = at - 6000; i < at + 6000; ++i) { const double e = double(s->left[size_t(i)]) * s->left[size_t(i)]; sum += e * i; weight += e; }
                most = std::max(most, std::abs(sum / std::max(1e-9, weight) - at - 200 * ratio));
            }
            fprintf(stderr, "     x%.2f, %.0f semitones: %.1f ms off\n", ratio, double(semitones), most / 48);
            b.check(most < 480, "a stretched hit is on its beat");
        }
    }
    // The microphone, heard live. Its clock is not that of the speakers
    for (const double drift : { 1.0, 1.0004, 0.9996 }) {
        LiveInput input;
        const int block = 256, period = 480;
        double given = 0, phase = 0;
        float waits = 0;
        std::vector<float> out;
        for (int k = 0; k < 4000; ++k) {        // 21 seconds
            given += block * drift;
            while (given >= period) {
                std::vector<float> in(size_t(period) * 2, 0.f);
                for (int i = 0; i < period; ++i) { in[size_t(i) * 2] = 0.5f * float(std::sin(phase)); phase += 2 * 3.14159265358979 * 440 / RATE; }
                input.push(in.data(), period);
                given -= period;
            }
            std::vector<float> l(block, 0.f), r(block, 0.f);
            input.pull(l.data(), r.data(), block, k < 3900, block, period, RATE);
            for (int i = 0; i < block; ++i) out.push_back(r[size_t(i)]);
            if (k < 3900) waits = std::max(waits, input.delay(RATE));
        }
        float jump = 0, quiet = 1;
        for (size_t i = 48000; i < 3890 * 256; ++i) jump = std::max(jump, std::abs(out[i] - out[i - 1]));
        for (size_t i = 48000; i + 4800 < 3890 * 256; i += 4800) { float peak = 0; for (size_t j = i; j < i + 4800; ++j) peak = std::max(peak, std::abs(out[j])); quiet = std::min(quiet, peak); }
        fprintf(stderr, "     clock x%.4f: steps of %.4f at most, waits %.1f ms\n", drift, double(jump), double(waits) * 1000);
        b.check(jump < 0.0315f && quiet > 0.48f, "the voice is heard without a hole or a click, on both sides");
        b.check(waits > 0.004f && waits < 0.022f, "with little delay");
        b.check(out.back() == 0.f && !input.howled(), "and stops softly");
    }
    {
        LiveInput input;
        std::vector<float> in(1024, 1.f), l(512), r(512);
        bool howled = false;
        for (int k = 0; k < 60 && !howled; ++k) { input.push(in.data(), 512); input.pull(l.data(), r.data(), 512, true, 512, 512, RATE); howled = input.howled(); }
        b.check(howled, "a howl is cut");
    }
    // Whatever was played before, an export is the same: each instrument and each effect forgets it
    {
        AudioEngine& e = b.app.engine();
        const QString path = b.dir.filePath(QStringLiteral("again.wav"));
        const auto render = [&] {
            AudioEngine::ExportOptions opt;
            opt.part = AudioEngine::ExportOptions::Part::Section;
            opt.wavPath = path;
            opt.bits = 32;
            opt.tailSeconds = 0.2;
            static unsigned drawn = 1;
            std::srand(++drawn);    // what plugins draw by themselves is never the same
            QString err;
            QFile file(path);
            return e.exportSong(opt, nullptr, &err) && file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
        };
        QStringList different;
        int tried = 0;
        const auto twice = [&](const QString& name) {
            b.app.notifyChanged(true);
            const QByteArray one = render();
            ++tried;
            if (one.size() < 10000 || one != render()) different << name;
        };
        const auto melody = [&](Project& p, InstrumentType type, int kind) -> Track& {
            Track& t = p.addTrack(TrackKind::Instrument, type, QStringLiteral("Lead"));
            t.params = initialParams(type);
            Pattern pat;
            pat.id = p.newId();
            for (int i = 0; i < 12; ++i) { Note n; n.start = i * PPQ / 4; n.length = PPQ / 3; n.key = 48 + i * 5 % 24 - kind; pat.notes.push_back(n); }
            p.patterns.push_back(pat);
            Clip c;
            c.id = p.newId(); c.track = t.id; c.patternId = pat.id; c.type = ClipType::Notes; c.length = TICKS_PER_BAR;
            p.clips.push_back(c);
            return t;
        };
        // As they come, then with their settings anywhere
        std::mt19937 rng(7);
        const auto turn = [&](std::vector<float>& params, const auto& infos) { for (size_t i = 0; i < params.size() && i < infos.size(); ++i) params[i] = infos[i].toValue(float(rng() % 101) / 100.f); };
        for (int round = 0; round < 2; ++round) {
            for (const InstrumentType type : nativeInstruments()) {
                Project& p = b.fresh();
                { auto g = p.lock(); Track& t = melody(p, type, 0); if (round) turn(t.params, instrumentParams(type)); }
                twice(instrumentName(type));
            }
            for (const EffectType type : nativeEffects()) {
                Project& p = b.fresh();
                {
                    auto g = p.lock();
                    Track& t = melody(p, InstrumentType::Synth, 0);
                    EffectSlot fx;
                    fx.uid = p.newId();
                    fx.type = type;
                    fx.params = defaultValues(effectParams(fx.type));
                    if (round) {        // on a part of the sound only, too
                        turn(fx.params, effectParams(fx.type));
                        fx.part = EffectPart(rng() % 5);
                        fx.amount = 0.6f;
                        fx.trim = -3.f;
                    }
                    t.effects.push_back(fx);
                }
                twice(effectName(type));
            }
        }
        fprintf(stderr, "     %d instruments and effects\n", tried);

        // Sound cards ask for blocks of any size: what is heard is what is exported
        QStringList coarse;
        const auto heard = [&](int block) {
            AudioEngine::ExportOptions nothing;
            nothing.part = AudioEngine::ExportOptions::Part::Range;
            nothing.to = 1;
            nothing.tailSeconds = 0;
            QString err;
            e.exportSong(nothing, nullptr, &err);       // everything forgets what it played
            e.setPosition(0);
            e.play();
            std::vector<float> all, out(size_t(block) * 2);
            while (all.size() < 2 * 48000) { e.audioCallback(out.data(), block); all.insert(all.end(), out.begin(), out.end()); }
            e.stop();
            all.resize(2 * 48000);
            return all;
        };
        const auto anySize = [&](const QString& name) {
            b.app.notifyChanged(true);
            const auto one = heard(512);
            double loud = 1e-3;
            for (float v : one) loud += double(v) * double(v);
            for (const int block : { 441, 37 }) {
                const auto other = heard(block);
                double off = 0;
                for (size_t i = 0; i < one.size(); ++i) off += std::pow(double(one[i]) - double(other[i]), 2);
                if (const double part = std::sqrt(off / loud); part > 0.03) { coarse << QStringLiteral("%1 (%2: %3 %)").arg(name).arg(block).arg(part * 100, 0, 'f', 1); break; }
            }
        };
        for (const InstrumentType type : nativeInstruments()) {
            Project& p = b.fresh();
            { auto g = p.lock(); melody(p, type, 0); }
            anySize(instrumentName(type));
        }
        b.check(coarse.isEmpty(), qPrintable(QStringLiteral("instruments sound the same with any size of block %1").arg(coarse.join(QLatin1String(", ")))));
        b.check(tried > 40 && different.isEmpty(), qPrintable(QStringLiteral("a song that is exported again is the same file %1").arg(different.join(QLatin1String(", ")))));
    }
    // Tracks shared between the cores: the same sound as one after the other, to the last bit
    {
        AudioEngine& e = b.app.engine();
        const QString path = b.dir.filePath(QStringLiteral("cores.wav"));
        double alone = 0, shared = 0;
        QStringList different;
        const auto render = [&](const QString& id, int cores, double& seconds) {
            b.app.newProject(id);
            Project& p = b.app.project();
            {
                auto g = p.lock();
                // Tracks that listen to one above, to one below, and to each other
                const int count = int(p.tracks.size());
                for (int i = 0; i < count; ++i) {
                    EffectSlot fx;
                    fx.uid = p.newId();
                    fx.type = EffectType::Compressor;
                    fx.params = defaultValues(effectParams(fx.type));
                    if (const int s = sidechainParam(fx.type); s >= 0 && i % 3) fx.params[size_t(s)] = float((i * 5 + 1) % count + 1);
                    p.tracks[size_t(i)].effects.push_back(fx);
                }
            }
            b.app.notifyChanged(true);
            e.syncRuntime();
            e.setCores(cores, true);
            AudioEngine::ExportOptions opt;
            opt.part = AudioEngine::ExportOptions::Part::Section;
            opt.wavPath = path;
            opt.bits = 32;
            QElapsedTimer clock;
            clock.start();
            QString err;
            static unsigned drawn = 1;
            std::srand(++drawn);    // what plugins draw by themselves is never the same
            if (!e.exportSong(opt, nullptr, &err)) return QByteArray();
            seconds += double(clock.nsecsElapsed()) * 1e-9;
            QFile file(path);
            return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
        };
        for (const auto& t : Extensions::get().templates) {
            if (!QStringList { "halfstar.synthwave", "halfstar.amapiano", "halfstar.techno", "halfstar.pop" }.contains(t.id)) continue;
            const QByteArray one = render(t.id, 1, alone), several = render(t.id, 4, shared);
            if (one.size() > 100000 && one == several) continue;
            different << t.id;
        }
        e.setCoresFromSettings();
        fprintf(stderr, "     one core: %.2f s, shared: %.2f s\n", alone, shared);
        b.check(different.isEmpty(), qPrintable(QStringLiteral("tracks computed at once sound the same %1").arg(different.join(QLatin1Char(' ')))));
    }
    // Someone who plays without a metronome: the song goes with them
    {
        // Two minutes that go from 96 to 84 and up to 108 BPM, each hit a little beside its beat
        std::vector<double> beat { 0.83 };
        std::vector<double> bars;
        unsigned seed = 5;
        const auto chance = [&] { seed = seed * 1103515245u + 12345u; return double((seed >> 16) & 0x7fff) / 32768 - 0.5; };
        while (beat.back() < 118) { const double t = beat.back(); beat.push_back(t + 60 / (96 + 12 * std::sin(t / 19))); }
        std::vector<float> x(size_t(121 * RATE), 0.f);
        const auto hit = [&](double at, double hz, double length, double gain, bool noise) { for (int i = 0; i < int(length * 5 * RATE); ++i) if (const size_t k = size_t(at * RATE) + size_t(i); k < x.size()) x[k] += float(gain * std::exp(-i / (length * RATE)) * (noise ? 2 * chance() : std::sin(6.2831853 * hz * i / RATE))); };
        for (size_t i = 0; i + 1 < beat.size(); ++i) {
            const double at = beat[i] + 0.012 * chance();
            const bool one = i % 4 == 1;        // it begins with one beat before the bar
            if (one) bars.push_back(beat[i]);
            if (one || (i % 4 == 3 && i % 3)) hit(at, 60, 0.08, 0.7, false);
            if (i % 4 == 2 || i % 4 == 0) hit(at, 0, 0.05, 0.3, true);
            if (i % 5) hit(beat[i] + 0.5 * (beat[i + 1] - beat[i]) + 0.015 * chance(), 0, 0.015, 0.1, true);
            hit(at, 220 * (1 + (i / 4) % 3 * 0.25), 0.2, 0.12, false);
        }
        const QString file = b.dir.filePath(QStringLiteral("free.wav"));
        SampleCache::writeWav(file, x.data(), x.data(), int(x.size()), RATE, 24);
        const SamplePtr sound = SampleCache::instance().get(file);
        QElapsedTimer clock;
        clock.start();
        const auto found = beats::find(*sound);
        const auto took = clock.elapsed();
        int right = 0;
        for (const double t : beat) right += std::any_of(found.begin(), found.end(), [&](const beats::Beat& f) { return std::abs(f.at - t) < 0.03; });
        fprintf(stderr, "     %d beats of %d, %d found, in %lld ms\n", right, int(beat.size()), int(found.size()), (long long)took);
        b.check(right > int(beat.size()) * 95 / 100 && int(found.size()) < int(beat.size()) * 105 / 100, "the beats of someone who plays freely are found");
        Project& p = b.fresh();
        int clip, voice, notes;
        {
            auto g = p.lock();
            const int track = p.addTrack(TrackKind::Audio, InstrumentType::Sampler, QStringLiteral("Free")).id, other = p.addTrack(TrackKind::Audio, InstrumentType::Sampler, QStringLiteral("Voice")).id;
            const auto add = [&](int on, double from, double to) { Clip c; c.id = p.newId(); c.track = on; c.type = ClipType::Audio; c.audioPath = file; c.start = int(from * 192); c.offset = c.start; c.length = int((to - from) * 192); p.clips.push_back(c); return c.id; };
            clip = add(track, 0, 120);
            voice = add(other, 30, 60);         // recorded with it: the same moments
            notes = p.addNoteClip(p.addTrack(TrackKind::Instrument, InstrumentType::Synth, QStringLiteral("Keys")).id, 8 * TICKS_PER_BAR, TICKS_PER_BAR).id;
        }
        b.app.notifyChanged(true);
        b.app.commit(QStringLiteral("test"));
        b.app.engine().prepareOffline(RATE);
        const auto worst = [&](const std::vector<double>& wanted) {
            const TempoMap map = p.tempoMap();
            const Clip& c = *p.clip(clip);
            const double zero = map.secondsAt(c.start - c.offset);
            double most = 0;
            for (const double t : wanted) { const double tick = map.tickAt(zero + t); most = std::max(most, std::abs(map.secondsBetween(std::round(tick / TICKS_PER_BAR) * TICKS_PER_BAR, tick))); }
            return most;
        };
        ClipController clips;
        b.app.selectClips({ clip, voice }, clip);
        QString said;
        const auto heard = QObject::connect(&b.app, &App::statusMessage, [&](const QString& text) { said = text; });
        clips.songFollows();
        fprintf(stderr, "     %s Worst bar: %.1f ms, %d changes\n", qPrintable(said), worst(bars) * 1000, int(p.tempos.size()));
        b.check(worst(bars) < 0.04 && !p.clip(clip)->tempoSync && p.clip(notes)->start == 8 * TICKS_PER_BAR, "the bars of the song begin with those of the player");
        const auto places = [&] { const TempoMap map = p.tempoMap(); const auto zero = [&](int id) { const Clip& c = *p.clip(id); return map.secondsAt(c.start - c.offset); }; return zero(voice) - zero(clip); };
        fprintf(stderr, "     %.1f ms apart\n", places() * 1000);
        b.check(std::abs(places()) < 0.012, "what was recorded together stays together");
        // Heard as it was played
        p.looping = false;
        const auto y = b.play(5 * RATE);
        double first = -1;
        for (size_t i = 0; i < y.size() && first < 0; ++i) if (std::abs(y[i]) > 0.02f) first = double(i) / RATE;
        const double due = p.tempoMap().secondsAt(p.clip(clip)->start) + beat[0];
        fprintf(stderr, "     heard at %.3f s, %.3f s wanted\n", first, due);
        b.check(std::abs(first - due) < 0.02, "and it is heard there, as it was played");
        std::vector<double> later;
        for (size_t i = 2; i < beat.size(); i += 4) later.push_back(beat[i]);
        clips.songFollows(QStringLiteral("later"));
        b.check(worst(later) < 0.04, "the bars can begin one beat later");
        clips.songFollows(QStringLiteral("off"));
        std::vector<double> between;
        for (size_t i = 2; i + 1 < beat.size(); i += 4) between.push_back(0.5 * (beat[i] + beat[i + 1]));
        b.check(worst(between) < 0.04, "or half a beat");
        clips.songFollows(QStringLiteral("off"));
        clips.songFollows(QStringLiteral("half"));
        const double slow = p.tempoAt(p.clip(clip)->start + p.clip(clip)->length / 2.0);
        clips.songFollows(QStringLiteral("twice"));
        const double back = p.tempoAt(p.clip(clip)->start + p.clip(clip)->length / 2.0);
        b.check(slow > 40 && slow < 56 && back > 82 && back < 110 && std::isfinite(back), "or be counted half as fast, and as before");
        clips.songFollows(QStringLiteral("twice"));
        b.check(p.tempoAt(p.clip(clip)->start + p.clip(clip)->length / 2.0) > 160, "or twice");
        for (int i = 0; i < 7; ++i) b.app.undo();
        b.check(p.tempos.empty() && p.clip(clip)->start == 0 && p.clip(voice)->start == 30 * 192, "all of it is undone");
        // A noise has no beat
        for (float& v : x) v = float(0.2 * chance());
        for (size_t i = 0; i < x.size(); ++i) x[i] *= float(std::min(1.0, double(i) / RATE));
        const QString hiss = b.dir.filePath(QStringLiteral("hiss.wav"));
        SampleCache::writeWav(hiss, x.data(), x.data(), int(x.size()), RATE, 24);
        const auto none = beats::find(*SampleCache::instance().get(hiss));
        fprintf(stderr, "     %d in a noise\n", int(none.size()));
        b.check(none.empty(), "no beat is found where there is none");
        // Real music, whose tempo is known: the templates, with a tempo that moves
        for (const char* id : { "halfstar.trap", "halfstar.house", "halfstar.lofi", "halfstar.pop", "halfstar.reggaeton" }) {
            b.app.newProject(QString::fromLatin1(id));
            Project& q = b.app.project();
            { auto g = q.lock(); for (int bar = 1; bar < 12; ++bar) q.tempos.push_back({ bar * TICKS_PER_BAR, q.bpm * (1 + 0.05 * std::sin(bar * 0.9)), false }); }
            b.app.notifyChanged(true);
            AudioEngine::ExportOptions opt;
            opt.wavPath = b.dir.filePath(QStringLiteral("%1.wav").arg(QString::fromLatin1(id).section('.', 1)));
            opt.tailSeconds = 0;
            QString error;
            b.app.engine().exportSong(opt, nullptr, &error);
            const SamplePtr music = SampleCache::instance().get(opt.wavPath);
            const auto got = music ? beats::find(*music, 110) : std::vector<beats::Beat>();
            const TempoMap map = q.tempoMap();
            int on = 0;
            for (const auto& g : got) { const double tick = map.tickAt(g.at), step = PPQ; on += std::abs(map.secondsBetween(std::round(tick / step) * step, tick)) < 0.035; }
            const double each = got.size() > 1 ? 60 * double(got.size() - 1) / (got.back().at - got.front().at) : 0;
            fprintf(stderr, "     %s at %.0f: counted at %.0f, %d of %d on a beat, bar on %d (beat %.2f)\n", id, q.bpm, each, on, int(got.size()), beats::firstOfBar(got, 4), got.empty() ? -1. : std::fmod(map.tickAt(got[size_t(beats::firstOfBar(got, 4))].at) / PPQ, 4));
            b.check(int(got.size()) > 20 && on * 10 >= int(got.size()) * 9, "beats of real music, that slows down and speeds up");
        }
        QObject::disconnect(heard);
    }
    // Templates are heard on the welcome screen, and the project that is open knows nothing of it
    {
        Project& p = b.fresh();
        b.app.notifyChanged(true);
        b.app.engine().prepareOffline(RATE);
        const QJsonObject before = p.toJson();
        SongPreview listen;
        const auto wait = [&] { QElapsedTimer clock; clock.start(); while (clock.elapsed() < 60000 && (listen.preparing() || !b.app.engine().isPreviewing()) && !listen.current().isEmpty()) QCoreApplication::processEvents(QEventLoop::AllEvents, 20); return clock.elapsed(); };
        listen.toggle(QStringLiteral("halfstar.trap"));
        const auto first = wait();
        const float loud = level(b.listen(96000), 0, 96000);
        b.check(listen.current() == QStringLiteral("halfstar.trap") && loud > 0.05f, "a template is heard before it is chosen");
        b.check(p.toJson() == before && !b.app.engine().isPlaying(), "the project that is open is as it was");
        listen.toggle(QStringLiteral("halfstar.trap"));
        b.check(listen.current().isEmpty() && !b.app.engine().isPreviewing(), "it stops");
        listen.toggle(QStringLiteral("halfstar.trap"));
        const auto second = wait();
        fprintf(stderr, "     heard after %lld ms, then %lld ms\n", (long long)first, (long long)second);
        b.check(second < 200, "it is ready the second time");
        // Another one is wanted while the first is being prepared
        listen.toggle(QStringLiteral("halfstar.house"));
        QTimer::singleShot(60, &listen, [&] { listen.toggle(QStringLiteral("halfstar.lofi")); });
        wait();
        b.check(listen.current() == QStringLiteral("halfstar.lofi") && b.app.engine().isPreviewing(), "the last one that was asked for is heard");
        listen.stop();
    }
    // A band: each track from its own input of the sound card
    {
        Project& p = b.fresh();
        p.looping = false;
        AudioEngine& e = b.app.engine();
        int ids[3] {};
        {
            auto g = p.lock();
            const int inputs[] = { 2, -3, 7 };
            for (int i = 0; i < 3; ++i) { Track& t = p.addTrack(TrackKind::Audio, InstrumentType::Sampler, QStringLiteral("Mic / 1")); t.input = inputs[i]; ids[i] = t.id; }
        }
        const auto usual = e.click();
        auto noCount = usual;
        noCount.countIn = 0;
        e.setClick(noCount);
        e.setRecordingsDir(b.dir.path());
        e.setRecordArmed(true, ids[0]);
        const bool added = e.recordOn(ids[1], true) && e.recordOn(ids[2], true) && e.recordedTracks() == 3 && e.isRecordedOn(ids[1]);
        e.shutdown();                   // no sound card here, whatever the computer has
        e.setInputChannels(4);
        e.setPosition(0);
        e.play();
        std::vector<float> in(BLOCK * 4), out(BLOCK * 2);
        for (size_t i = 0; i < in.size(); ++i) in[i] = 0.1f * float(i % 4 + 1);
        for (int k = 0; k < 200; ++k) { e.audioCallback(out.data(), BLOCK); e.captureCallback(in.data(), BLOCK); }
        const bool refused = !e.recordOn(ids[1], false);
        e.stop();
        e.setRecordArmed(false, 0);
        e.setInputChannels(0);
        e.setRecordingsDir({});
        b.check(added && refused && !e.isRecordedOn(ids[0]), "tracks are added to a recording, not while it runs");
        // Two bars are counted before the next one
        {
            auto two = usual;
            two.countIn = 2;
            e.setClick(two);
            e.setRecordingsDir(b.dir.path());
            e.setRecordArmed(true, ids[0]);
            e.shutdown();
            e.setInputChannels(4);
            e.setPosition(0);
            e.play();
            Stereo counted;
            const auto pass = [&](int blocks) { for (int k = 0; k < blocks; ++k) { e.audioCallback(out.data(), BLOCK); e.captureCallback(in.data(), BLOCK); for (int i = 0; i < BLOCK; ++i) counted.push_back(out[size_t(i) * 2]); } };
            pass(390);
            const bool counting = e.countingIn() && !e.isRecording() && e.positionTicks() == 0;
            pass(20);
            const bool then = !e.countingIn() && e.isRecording() && e.positionTicks() > 0;
            e.stop();
            e.setRecordArmed(false, 0);
            e.setInputChannels(0);
            e.setRecordingsDir({});
            e.setClick(usual);
            int clicks = 0;
            for (int beat = 0; beat < 8; ++beat) clicks += level(counted, size_t(beat) * 24000, size_t(beat) * 24000 + 400) > 0.02f;
            b.check(counting && then && clicks == 8, "two bars are counted before a recording");
        }
        const float wanted[3][2] = { { 0.2f, 0.2f }, { 0.3f, 0.4f }, { 0, 0 } };
        bool good = p.clips.size() == 3;
        for (size_t i = 0; good && i < 3; ++i) {
            const Clip& c = p.clips[i];
            const SamplePtr s = SampleCache::instance().get(c.audioPath);
            good = s && c.track == ids[i] && c.start == p.clips[0].start && c.length == p.clips[0].length && s->frames() > RATE
                && std::abs(s->left[RATE / 2] - wanted[i][0]) < 1e-3f && std::abs(s->right[RATE / 2] - wanted[i][1]) < 1e-3f;
        }
        b.check(good, "several tracks are recorded at once, each from its own input");
        Project again;
        b.check(again.fromJson(p.toJson()) && again.track(ids[1]) && again.track(ids[1])->input == -3, "the input of a track is saved");
    }
    // The studio records itself: what is recorded sounds as what was heard, to the sample
    {
        AudioEngine& e = b.app.engine();
        const auto usual = e.click();
        auto noCount = usual;
        noCount.countIn = 0;
        e.setClick(noCount);
        const QString wave = b.sound(QStringLiteral("live-wave.wav"), 4 * 96000, [](int i) { return float(0.4 * std::sin(double(i) * i * 1e-7)); });
        int drums = 0, bass = 0, tape = 0;
        const auto song = [&](int source) -> Project& {
            Project& p = b.fresh();
            e.setRecordingsDir(b.dir.path());
            p.looping = false;
            drums = b.audioTrack(p, QStringLiteral("Drums"), wave, 4);
            bass = b.audioTrack(p, QStringLiteral("Bass"), flat, 4);
            tape = b.audioTrack(p, QStringLiteral("Tape"), tick, 4);     // what it plays already is not in the recording
            auto g = p.lock();
            b.addLimiter(p, *p.track(bass));
            b.addLimiter(p, p.master);
            p.master.volume = 0.6f;
            p.track(drums)->volume = 0.5f;
            p.track(drums)->pan = -0.4f;
            p.track(tape)->source = source == 1 ? drums : source;
            return p;
        };
        const auto play = [&](int frames) { e.stop(); b.listen(9600); return b.play(frames); };       // nothing rings from before
        // Records two seconds, and gives what was heard meanwhile
        const auto record = [&] {
            e.setRecordArmed(true, tape);
            e.setMetronome(true);
            e.shutdown();
            const bool ready = e.canRecord() && !e.hasInput();
            play(96000);
            e.setMetronome(false);
            e.setRecordArmed(false, 0);
            return ready;
        };
        const auto apart = [](const Stereo& x, const Stereo& y, size_t from) { float m = 0; for (size_t i = from; i < 90000; ++i) m = std::max(m, std::abs(x[i] - y[i])); return m; };
        const auto only = [&](Project& p, std::vector<int> ids) { auto g = p.lock(); for (Track& t : p.tracks) t.muted = std::find(ids.begin(), ids.end(), t.id) == ids.end(); };
        for (const float early : { 0.f, -20.f, 15.f }) {
            Project& p = song(1);
            { auto g = p.lock(); p.track(drums)->delay = early; }
            const bool ready = record();
            only(p, { drums });
            const Stereo first = play(90000);
            only(p, { tape });
            { auto g = p.lock(); std::erase_if(p.clips, [&](const Clip& c) { return c.track == tape && c.audioPath == tick; }); }
            const Stereo again = play(90000);
            // What is wanted before the song begins is on no recording of it
            const float off = apart(first, again, early < 0 ? 1500 : 0);
            fprintf(stderr, "     timing %g ms: %g apart, level %g\n", double(early), double(off), double(level(first, 0, 90000)));
            b.check(ready && level(first, 0, 90000) > 0.02f && off < 1e-4f, "a track recorded live sounds as it did, without a microphone");
        }
        {
            Project& p = song(Track::THE_SONG);
            record();
            only(p, { drums, bass });
            const Stereo first = play(90000);
            only(p, { tape });
            { auto g = p.lock(); std::erase_if(p.clips, [&](const Clip& c) { return c.track == tape && c.audioPath == tick; }); }
            const float off = apart(first, play(90000), 0);
            fprintf(stderr, "     the song: %g apart\n", double(off));
            b.check(off < 1e-4f, "the song recorded live sounds as it did, without the metronome");
        }
        {
            Project& p = song(Track::THE_MASTER);
            record();
            only(p, { drums, bass });
            const Stereo first = play(90000);
            int late = 0;
            SamplePtr s;
            for (const Clip& c : p.clips) if (c.track == tape && c.audioPath != tick) s = SampleCache::instance().get(c.audioPath);
            // What comes out is late by the delay of the plugins, which the recording has not
            float off = 1;
            for (int d = 0; s && d < 2000 && off > 1e-4f; ++d) { late = d; off = 0; for (size_t i = 0; i < 40000 && off <= 1e-4f; ++i) off = std::max(off, std::abs(first[i + size_t(d)] - s->left[i])); }
            fprintf(stderr, "     the master: %g apart, %d samples late\n", double(off), late);
            b.check(off < 1e-4f && late > 0, "the song recorded with the effects of the master is what comes out");
            Project again;
            b.check(again.fromJson(p.toJson()) && again.track(tape)->source == Track::THE_MASTER, "what a track is recorded from is saved");
        }
        {
            Project& p = song(1);
            { auto g = p.lock(); p.removeTrack(drums); }
            b.check(p.track(tape)->source == 0, "a track recorded from one that is gone listens to the microphone again");
        }
        e.setRecordingsDir({});
        e.setClick(usual);
    }
    // An effect as loud as the sound without it, measured while it plays
    {
        Project& p = b.fresh();
        AudioEngine& e = b.app.engine();
        const int id = b.audioTrack(p, QStringLiteral("Tone"), b.sound(QStringLiteral("tone.wav"), 8 * 96000, [](int i) { return float(0.1 * std::sin(2 * M_PI * 440 * i / 48000.0)); }), 8);
        int uid = 0;
        {
            auto g = p.lock();
            EffectSlot fx;
            fx.uid = uid = p.newId();
            fx.type = EffectType::EQ;
            fx.params = defaultValues(effectParams(fx.type));
            const auto& infos = effectParams(fx.type);
            for (size_t i = 0; i < infos.size(); ++i) { if (infos[i].name == QStringLiteral("Mid freq")) fx.params[i] = 440; if (infos[i].name == QStringLiteral("Mid")) fx.params[i] = 9; }
            p.track(id)->effects.push_back(fx);
        }
        b.app.notifyChanged(true);
        e.shutdown();
        std::vector<float> out(BLOCK * 2);
        const auto listen = [&](double seconds) {       // the loudness of its second half
            double sum = 0;
            const int blocks = int(seconds * RATE / BLOCK);
            for (int k = 0; k < blocks; ++k) { e.audioCallback(out.data(), BLOCK); if (k >= blocks / 2) for (int i = 0; i < BLOCK; ++i) sum += double(out[size_t(i) * 2]) * out[size_t(i) * 2]; }
            return 10 * std::log10(sum / double((blocks - blocks / 2) * BLOCK) + 1e-20);
        };
        const auto bypass = [&](bool on) { auto g = p.lock(); p.track(id)->effects[0].bypass = on; };
        e.measureLoudness(-1);
        e.measureLoudness(id);
        e.setPosition(0);
        e.play();
        float one = 0, all = 0;
        const bool early = e.effectLoudness(uid, &one);
        const double loud = listen(3);
        const bool known = e.effectLoudness(uid, &one) && e.chainLoudness(&all);
        b.check(!early && known && std::abs(one - 9) < 0.5f && std::abs(all - one) < 0.05f, "how much louder an effect makes the sound");
        e.playBare(id, all);
        const double bare = listen(1);
        e.playBare(-1, 0);
        b.check(std::abs(bare - loud) < 0.3, "the track without its effects, as loud as with them");
        { auto g = p.lock(); p.track(id)->effects[0].trim = -one; }
        const double trimmed = listen(1);
        bypass(true);
        const double plain = listen(1);
        bypass(false);
        e.stop();
        b.check(std::abs(trimmed - plain) < 0.3 && loud > plain + 8, "an effect on and off at the same loudness");
        Project again;
        b.check(again.fromJson(p.toJson()) && again.track(id) && std::abs(again.track(id)->effects[0].trim + one) < 0.01f, "and it is saved");
        e.measureLoudness(-1);
    }
    // The playhead that is seen glides between blocks of sound, and never goes back but at the end of a loop
    {
        Project& p = b.fresh();
        AudioEngine& e = b.app.engine();
        b.audioTrack(p, QStringLiteral("Glide"), b.sound(QStringLiteral("glide.wav"), 96000, [](int) { return 0.1f; }));
        b.start();
        std::vector<float> out(2 * 2048);
        const auto t0 = std::chrono::steady_clock::now();
        const auto now = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); };
        double played = 0, before = -1, back = 0, jump = 0, away = 0;
        int seen = 0, still = 0;
        while (now() < 0.8) {
            if (now() >= played) { e.audioCallback(out.data(), 2048); played += 2048.0 / RATE; }      // 43 milliseconds each
            const double at = e.shownTicks();
            if (before >= 0 && seen > 20) { back = std::max(back, before - at); jump = std::max(jump, at - before); still += at == before; away = std::max(away, std::abs(at - now() * 192)); }     // 120 BPM: 192 ticks a second
            before = at;
            ++seen;
            std::this_thread::sleep_for(std::chrono::milliseconds(4));
        }
        e.stop();
        fprintf(stderr, "     %d looks: %.2f ticks forward at the most, %.3f back, %.1f away from the clock\n", seen, jump, back, away);
        b.check(seen > 40 && back <= 0 && still == 0 && jump < 6 && away < 12 && e.shownTicks() == e.positionTicks(), "the playhead glides between two blocks of sound");
    }
    // A part of an effect, and an effect on a part of the sound
    {
        Project& p = b.fresh();
        AudioEngine& e = b.app.engine();
        // The two sides are not the same; a low note and a high one
        const QString file = b.dir.filePath(QStringLiteral("two-sides.wav"));
        {
            std::vector<float> l(4 * 96000), r(l.size());
            for (size_t i = 0; i < l.size(); ++i) {
                const double t = double(i) / RATE, low = 0.2 * std::sin(2 * M_PI * 60 * t), high = 0.1 * std::sin(2 * M_PI * 3000 * t);
                l[i] = float(low + high);
                r[i] = float(low - 0.4 * high);
            }
            SampleCache::writeWav(file, l.data(), r.data(), int(l.size()), RATE, 32);
        }
        const int id = b.audioTrack(p, QStringLiteral("Wide"), file, 4);
        using Heard = std::array<std::vector<float>, 2>;
        const auto listen = [&](int frames) {
            Heard out;
            std::vector<float> buf(2 * BLOCK);
            while (int(out[0].size()) < frames) {
                e.audioCallback(buf.data(), BLOCK);
                for (size_t i = 0; i < size_t(BLOCK); ++i) for (size_t c = 0; c < 2; ++c) out[c].push_back(buf[2 * i + c]);
            }
            return out;
        };
        const auto with = [&](EffectType type, std::initializer_list<std::pair<const char*, float>> set, float amount, EffectPart part, bool bypass = false) {
            {
                auto g = p.lock();
                EffectSlot fx;
                fx.uid = p.newId();
                fx.type = type;
                const auto& infos = effectParams(type);
                fx.params = defaultValues(infos);
                for (const auto& [name, v] : set) for (size_t i = 0; i < infos.size(); ++i) if (infos[i].name == QLatin1String(name)) fx.params[i] = v;
                fx.amount = amount;
                fx.part = part;
                fx.split = 500;
                fx.bypass = bypass;
                p.track(id)->effects = { fx };
                ++p.structureVersion;
            }
            b.start();
            Heard out = listen(RATE);
            e.stop();
            return out;
        };
        // How far from each other, after the start: `late` samples are waited for by the second
        const auto apart = [](const Heard& x, const Heard& y, int late = 0) {
            double most = 0;
            for (size_t c = 0; c < 2; ++c) for (size_t i = RATE / 4; i + size_t(late) < x[c].size(); ++i) most = std::max(most, double(std::abs(x[c][i] - y[c][i + size_t(late)])));
            return most;
        };
        const auto strength = [](const std::vector<float>& x, double hz) {
            double re = 0, im = 0;
            for (size_t i = RATE / 2; i < size_t(RATE); ++i) { re += x[i] * std::cos(2 * M_PI * hz * double(i) / RATE); im += x[i] * std::sin(2 * M_PI * hz * double(i) / RATE); }
            return std::hypot(re, im) / (RATE / 4);
        };
        const Heard bare = with(EffectType::Saturation, {}, 1, EffectPart::All, true);
        const Heard full = with(EffectType::Saturation, { { "Drive", 0.8f } }, 1, EffectPart::All);
        const Heard half = with(EffectType::Saturation, { { "Drive", 0.8f } }, 0.5f, EffectPart::All);
        Heard middle = bare;
        for (size_t c = 0; c < 2; ++c) for (size_t i = 0; i < middle[c].size(); ++i) middle[c][i] = (bare[c][i] + full[c][i]) / 2;
        b.check(apart(bare, with(EffectType::Saturation, { { "Drive", 0.8f } }, 0, EffectPart::All)) < 1e-6 && apart(bare, full) > 0.05 && apart(half, middle) < 1e-5, "the amount of an effect goes from the bare sound to the effect alone");
        // One that looks ahead: the bare part waits for it
        const auto limiter = std::initializer_list<std::pair<const char*, float>> { { "Ceiling", 0 } };
        const Heard late = with(EffectType::Limiter, limiter, 1, EffectPart::All);
        double comb = 0;
        for (const EffectPart part : { EffectPart::All, EffectPart::Middle, EffectPart::Sides })
            for (const float amount : { 0.f, 0.5f, 1.f }) comb = std::max(comb, apart(late, with(EffectType::Limiter, limiter, amount, part)));
        b.check(comb < 1e-5, "the sound beside an effect that looks ahead waits for it");
        const auto quiet = std::initializer_list<std::pair<const char*, float>> { { "Low", -18 }, { "Mid", -18 }, { "Mid freq", 3000 }, { "High", -18 } };
        const Heard sides = with(EffectType::EQ, quiet, 1, EffectPart::Sides), lows = with(EffectType::EQ, quiet, 1, EffectPart::Low), highs = with(EffectType::EQ, quiet, 1, EffectPart::High);
        const auto wide = [&](const Heard& x) { return std::abs(strength(x[0], 3000) - strength(x[1], 3000)); };      // 0.1 and 0.04 with opposite signs
        const double middleLeft = (0.1 - 0.04) / 2;
        b.check(std::abs(strength(sides[0], 60) - 0.2) < 0.003 && std::abs(strength(sides[0], 3000) - middleLeft) < 0.02 && wide(sides) < wide(bare), "an effect on the sides leaves the middle as it is");
        b.check(strength(lows[0], 60) < 0.08 && std::abs(strength(lows[0], 3000) - 0.1) < 0.003, "an effect on the low notes leaves the high ones as they are");
        b.check(strength(highs[0], 3000) < 0.04 && std::abs(strength(highs[0], 60) - 0.2) < 0.003, "and the other way round");
        // Changed while it plays: no click. Moved by automation, saved, and copied
        with(EffectType::Limiter, limiter, 1, EffectPart::All);
        const int uid = p.track(id)->effects[0].uid;
        b.start();
        listen(RATE / 2);
        double click = 0;
        for (const EffectPart part : { EffectPart::Sides, EffectPart::Low, EffectPart::High, EffectPart::Middle, EffectPart::All })
            for (const float amount : { 0.f, 1.f }) {
                { auto g = p.lock(); p.track(id)->effects[0].part = part; p.track(id)->effects[0].amount = amount; }
                const Heard x = listen(RATE / 10);
                for (size_t i = 1; i < x[0].size(); ++i) click = std::max(click, double(std::abs(x[0][i] - x[0][i - 1])));
            }
        e.stop();
        fprintf(stderr, "     biggest step while the part and the amount change: %.3f (the sound itself: 0.045)\n", click);
        b.check(click < 0.1, "changed while the song plays, without a click");
        const ParamRef amount = resolveParam(p, QStringLiteral("fx/%1/%2/amount").arg(id).arg(uid)), split = resolveParam(p, QStringLiteral("fx/%1/%2/split").arg(id).arg(uid));
        b.check(amount.valid() && amount.info.unit == "%" && split.valid() && split.info.unit == "Hz", "they can be automated");
        { auto g = p.lock(); auto& fx = p.track(id)->effects[0]; fx.amount = 0.3f; fx.part = EffectPart::High; fx.split = 900; }
        Project again;
        const auto same = [](const EffectSlot& x) { return std::abs(x.amount - 0.3f) < 1e-4f && x.part == EffectPart::High && std::abs(x.split - 900) < 0.1f; };
        const auto chain = chains::fromJson(chains::toJson(p.track(id)->effects, QStringLiteral("x")), nullptr);
        b.check(again.fromJson(p.toJson()) && same(again.track(id)->effects[0]) && chain.size() == 1 && same(chain[0]), "and are saved, with the song and in a chain");
    }
    // One track covers another: it is seen, and room is made
    {
        const auto wave = [](double a, double hz, int i) { return float(a * std::sin(2 * M_PI * hz * i / 48000.0)); };
        const auto voice = [&](int i) { return wave(0.2, 440, i); };
        const auto pad = [&](int i) { return wave(0.25, 480, i) + wave(0.1, 5000, i); };
        std::vector<float> x(SpectrumAnalyser::SIZE), y = x;
        for (int i = 0; i < SpectrumAnalyser::SIZE; ++i) { x[size_t(i)] = voice(i); y[size_t(i)] = pad(i); }
        Masking masking(SpectrumAnalyser::BANDS, SpectrumAnalyser::LOW, SpectrumAnalyser::HIGH);
        const std::vector<float> silence(size_t(SpectrumAnalyser::BANDS), -200.f), mine = SpectrumAnalyser::decibels(x, 48000), theirs = SpectrumAnalyser::decibels(y, 48000);
        for (int i = 0; i < 60; ++i) masking.feed(mine, silence);
        const bool alone = masking.zones().empty();
        for (int i = 0; i < 60; ++i) masking.feed(mine, theirs);
        const auto zones = masking.zones();
        b.check(alone && zones.size() == 1 && zones[0].hz > 380 && zones[0].hz < 520 && std::abs(zones[0].level + 14) < 4, "where a track covers another, and only while both play");
        const EffectType type = effectForFeature(QStringLiteral("effect:Dynamic EQ"));
        EffectSlot room;
        room.type = type;
        b.check(roomFor(zones, 1, room), "made into a Dynamic EQ");
        Project& p = b.fresh();
        AudioEngine& e = b.app.engine();
        const int first = b.audioTrack(p, QStringLiteral("Voice"), b.sound(QStringLiteral("covered.wav"), 8 * 96000, voice), 8), second = b.audioTrack(p, QStringLiteral("Pad"), b.sound(QStringLiteral("covering.wav"), 8 * 96000, pad), 8);
        { auto g = p.lock(); p.track(first)->output = NO_OUTPUT; room.uid = p.newId(); p.track(second)->effects.push_back(room); }
        b.app.notifyChanged(true);
        e.shutdown();
        e.setPosition(0);
        e.play();
        const auto levels = [&] {       // of the pad, at its two notes
            std::vector<float> out(BLOCK * 2), heard;
            for (int k = 0; k < int(1.0 * RATE / BLOCK); ++k) { e.audioCallback(out.data(), BLOCK); for (int i = 0; i < BLOCK; ++i) heard.push_back(out[size_t(i) * 2]); }
            const auto tone = [&](double hz) { double c = 0, s = 0; const size_t n = heard.size() / 2; for (size_t i = 0; i < n; ++i) { const double w = 0.5 - 0.5 * std::cos(2 * M_PI * double(i) / double(n)), t = 2 * M_PI * hz * double(i) / RATE; c += w * heard[n + i] * std::cos(t); s += w * heard[n + i] * std::sin(t); } return 10 * std::log10(c * c + s * s + 1e-20); };
            return std::pair(tone(480), tone(5000));
        };
        const auto together = levels();
        { auto g = p.lock(); for (Clip& c : p.clips) if (c.track == first) c.muted = true; }
        levels();
        const auto apart = levels();
        e.stop();
        b.check(together.first < apart.first - 4 && std::abs(together.second - apart.second) < 1, "it steps back there, only while the other one plays");
    }
    // A mix to start from: whatever the faders were, the tracks end at the same place
    {
        using namespace roughmix;
        const auto named = [](const char* n, InstrumentType type = InstrumentType::Sampler) { Track t; t.name = QString::fromUtf8(n); t.type = type; return roleOf(t); };
        b.check(named("Lead vocal") == Role::Voice && named("Kick") == Role::Kick && named("Closed Hi-hat") == Role::Hat && named("Drums") == Role::Kit && named("808", InstrumentType::Bass808) == Role::Bass && named("Synth bass") == Role::Bass
                    && named("Clap") == Role::Clap && named("Soft pad") == Role::Pad && named("Electric piano") == Role::Keys && named("Riser") == Role::Effect && named("Track 4") == Role::Other, "what a track is, by its name");
        b.check(std::abs(faderDb(volumeOf(-7.f)) + 7) < 0.01f && std::abs(faderDb(1.f) - 3) < 0.01f, "faders in decibels and back");
        std::map<int, float> ends[2];
        float after = 0;
        int moved = 0;
        for (int round = 0; round < 2; ++round) {
            b.app.newProject(QStringLiteral("halfstar.trap"));
            Project& p = b.app.project();
            {
                auto g = p.lock();
                if (round) for (size_t i = 0; i < p.tracks.size(); ++i) p.tracks[i].volume = i % 2 ? 0.95f : 0.3f;
                p.tracks.front().muted = false;
            }
            b.app.notifyChanged(true);
            QString error;
            moved = roughmix::apply({}, &error);
            // A bus, and a track with nothing on it, stay where they are
            for (const Track& t : p.tracks) if (t.kind != TrackKind::Bus && std::any_of(p.clips.begin(), p.clips.end(), [&](const Clip& c) { return c.track == t.id; })) ends[round][t.id] = faderDb(t.volume);
            for (const Track& t : p.tracks) if (round && ends[0].count(t.id)) fprintf(stderr, "     %s: %.1f dB, %.1f dB\n", qPrintable(t.name), double(ends[0][t.id]), double(faderDb(t.volume)));
            if (round) { AudioEngine::ExportReport r; b.app.engine().exportSong({}, {}, &error, &r); after = r.lufs; }
        }
        float apart = 0;
        for (const auto& [id, db] : ends[0]) apart = std::max(apart, std::abs(db - ends[1][id]));
        fprintf(stderr, "     %.1f dB apart at the most, the song at %.1f LUFS\n", double(apart), double(after));
        b.check(moved > 3 && ends[0].size() > 3 && apart < 1.5f, "the same mix, wherever the faders were");
    }
    // A song that is ready to leave: its loudness, its peaks, and a tone that comes nearer
    {
        using namespace finish;
        const Tone& usual = usualTone();
        bool still = true;
        for (const Band& x : bandsFor(usual, usual, 1, 6)) still &= x.gain == 0;
        Tone dull = usual, louder = usual;
        for (int i = 0; i < BANDS; ++i) { louder[size_t(i)] += 20; if (bandHz(i) > 3000) dull[size_t(i)] -= 8; }
        for (const Band& x : bandsFor(louder, usual, 1, 6)) still &= x.gain == 0;
        const auto brighter = bandsFor(dull, usual, 1, 6);
        b.check(still && brighter.back().gain > 2 && brighter.front().gain < 1 && bandsFor(dull, usual, 0, 6).back().gain == 0, "the tone moves where it is far from the one that is wanted, and only there");
        for (const char* song : { "halfstar.trap", "halfstar.ambient" }) for (const float goal : { -14.f, -8.f }) {
            b.app.newProject(QLatin1String(song));
            Project& p = b.app.project();
            Goal g;
            g.lufs = goal;
            Report first, second;
            QString error;
            const bool ok = finish::run(g, {}, first, &error);
            const size_t count = p.master.effects.size();
            b.app.notifyChanged(true);
            AudioEngine::ExportReport r;
            b.app.engine().exportSong({}, {}, &error, &r);
            const bool again = finish::run(g, {}, second, &error);
            fprintf(stderr, "     %s to %.0f LUFS: %.1f, then %.1f%s; exported at %.1f, peaks at %.1f; again %.1f. %s\n", song, double(goal), double(first.before), double(first.after), first.held ? " (held)" : "",
                    double(r.lufs), double(r.truePeak), double(second.after), qPrintable(first.tone.join(QStringLiteral(" / "))));
            b.check(ok && again && (std::abs(first.after - goal) < 0.5f || (first.held && first.after < goal)) && std::abs(r.lufs - first.after) < 0.4f && r.truePeak < -0.7f, "a finished song is as loud as asked, and its peaks stay under -1 dB");
            b.check(p.master.effects.size() == count && std::abs(second.after - first.after) < 0.3f && std::abs(second.before - first.after) < 0.4f && p.master.effects.back().type == EffectType::Limiter, "done twice, it is only done once");
        }
    }
    // What is wrong in a mix, and the buttons that repair it
    {
        using namespace mixcheck;
        const auto heard = [](int id, const char* name, roughmix::Role role, float pan, const std::function<std::pair<float, float>(int)>& f) {
            Heard h;
            h.id = id; h.name = QLatin1String(name); h.role = role; h.pan = pan;
            h.sound.prepare(48000);
            std::vector<float> l(48000 * 3), r = l;
            for (int i = 0; i < int(l.size()); ++i) std::tie(l[size_t(i)], r[size_t(i)]) = f(i);
            h.sound.process(l.data(), r.data(), int(l.size()));
            return h;
        };
        const auto wave = [](double a, double hz, int i) { return float(a * std::sin(2 * M_PI * hz * i / 48000)); };
        const auto both = [](float x) { return std::pair(x, x); };
        const auto kinds = [](const std::vector<Finding>& l) { std::vector<std::pair<int, int>> k; for (const auto& f : l) k.push_back({ int(f.kind), f.track }); return k; };
        const std::vector<Heard> good {
            heard(0, "Master", roughmix::Role::Other, 0, [&](int i) { return both(wave(0.4, 200, i)); }),
            heard(1, "Bass", roughmix::Role::Bass, 0, [&](int i) { return both(wave(0.2, 60, i)); }),
            heard(2, "Voice", roughmix::Role::Voice, 0, [&](int i) { return both(wave(0.2, 500, i)); }),
            heard(3, "Keys", roughmix::Role::Keys, 0.5f, [&](int i) { return std::pair(wave(0.05, 700, i), wave(0.2, 700, i)); }) };
        b.check(look(good, true).empty(), "nothing is said about a mix that is fine");
        const std::vector<Heard> bad {
            heard(0, "Master", roughmix::Role::Other, 0, [&](int i) { return both(wave(1.3, 200, i)); }),
            heard(1, "Bass", roughmix::Role::Bass, 0, [&](int i) { return std::pair(wave(0.2, 60, i), wave(0.2, 60, i + 300)); }),
            heard(2, "Voice", roughmix::Role::Voice, -0.6f, [&](int i) { return std::pair(wave(0.02, 500, i) + wave(0.03, 45, i), wave(0.01, 500, i) + wave(0.015, 45, i)); }),
            heard(3, "Keys", roughmix::Role::Keys, 0, [&](int i) { return both(wave(0.3, 700, i)); }),
            heard(4, "Pad", roughmix::Role::Pad, 0, [&](int) { return both(0.f); }) };
        using K = std::vector<std::pair<int, int>>;
        b.check(kinds(look(bad, false)) == K { { Finding::Clips, 0 }, { Finding::TooLoud, 0 }, { Finding::WideLow, 1 }, { Finding::Leans, 2 }, { Finding::Buried, 2 }, { Finding::Rumble, 2 }, { Finding::Unheard, 4 } }, "and all that is wrong is found");

        Project& p = b.fresh();
        const int voice = b.audioTrack(p, QStringLiteral("Voice"), b.sound(QStringLiteral("small voice.wav"), 4 * 96000, [&](int i) { return wave(0.01, 500, i); }), 4);
        b.audioTrack(p, QStringLiteral("Keys"), b.sound(QStringLiteral("big keys.wav"), 4 * 96000, [&](int i) { return wave(0.9, 700, i); }), 4);
        { auto g = p.lock(); p.track(voice)->volume = 0.6f; p.master.effects.clear(); p.master.volume = 1; }
        b.app.notifyChanged(true);
        std::vector<Finding> found, left;
        QString error;
        const bool ran = run({}, found, &error);
        const auto has = [](const std::vector<Finding>& l, Finding::Kind k) { return std::any_of(l.begin(), l.end(), [&](const Finding& f) { return f.kind == k; }); };
        bool repaired = true;
        for (const Finding& f : found) if (!f.fix.isEmpty()) repaired &= repair(f);
        b.app.notifyChanged(true);
        b.check(ran && has(found, Finding::Clips) && has(found, Finding::Buried) && repaired && p.master.effects.size() == 1 && p.track(voice)->volume > 0.7f, "the buttons do what they say");
        b.check(run({}, left, &error) && !has(left, Finding::Clips), "and the song does not clip any more");
        b.app.newProject(QStringLiteral("halfstar.trap"));
        run({}, left, &error);
        for (const Finding& f : left) fprintf(stderr, "     trap: %s\n", qPrintable(f.title));
    }
    // A key that is let go is let go, whatever happened since it was pressed
    {
        Project& p = b.fresh();
        AudioEngine& e = b.app.engine();
        const int one = p.addTrack(TrackKind::Instrument, instrumentForFeature(QStringLiteral("instrument:Synth")), QStringLiteral("One")).id;
        const int two = p.addTrack(TrackKind::Instrument, instrumentForFeature(QStringLiteral("instrument:Synth")), QStringLiteral("Two")).id;
        { auto g = p.lock(); for (const int id : { one, two }) p.track(id)->params = defaultValues(instrumentParams(p.track(id)->type)); }
        b.app.notifyChanged(true);
        e.shutdown();
        std::vector<float> out(BLOCK * 2);
        const auto level = [&](double seconds) {
            float most = 0;
            const int blocks = int(seconds * RATE / BLOCK);
            for (int k = 0; k < blocks; ++k) { e.audioCallback(out.data(), BLOCK); if (k >= blocks - 8) for (const float v : out) most = std::max(most, std::abs(v)); }
            return most;
        };
        const auto rings = [&] { return level(0.3) > 0.01f; };
        const auto quiet = [&] { return level(6) < 1e-3f; };
        e.liveNote(one, 60, 0.9f, true);
        bool good = rings();
        e.liveNote(two, 60, 0, false);          // another track was selected meanwhile
        good &= quiet();
        b.check(good, "a key ends on the track where it began");
        e.liveNote(one, 62, 0.9f, true);
        e.liveNote(one, 62, 0.9f, true);        // two keyboards on the same note
        good = rings();
        e.liveNote(one, 62, 0, false);
        good &= quiet();
        b.check(good, "a key pressed twice ends once and for all");
        e.liveNote(one, 64, 0.9f, true);
        good = rings();
        e.play();
        level(0.2);
        e.stop();
        e.stop();
        b.check(good && level(0.2) < 1e-3f, "stop pressed twice: silence, at once");
    }
    // Punch in and out: a phrase in the middle of a take is sung again
    {
        Project& p = b.fresh();
        AudioEngine& e = b.app.engine();
        QSettings settings;
        const QVariant punch = settings.value("recording/punch"), bars = settings.value("recording/punchBars");
        settings.setValue("recording/punch", true);
        settings.setValue("recording/punchBars", 1);
        const int voice = b.audioTrack(p, QStringLiteral("Voice"), flat, 4), band = b.audioTrack(p, QStringLiteral("Band"), flat, 4);
        { auto g = p.lock(); p.track(band)->volume = 0; p.loopStart = 2 * TICKS_PER_BAR; p.loopEnd = 3 * TICKS_PER_BAR; }
        e.setRecordingsDir(b.dir.path());
        e.setRecordArmed(true, voice);
        e.shutdown();
        e.setInputChannels(1);
        b.app.notifyChanged(true);
        e.play();
        const bool early = e.positionTicks() == TICKS_PER_BAR && !e.countingIn();
        std::vector<float> in(BLOCK), out(BLOCK * 2);
        Stereo heard;
        int blocks = 0;
        std::vector<LivePeaks::Peak> shown;
        for (; blocks < 1200 && !e.punchOver(); ++blocks) {
            if (blocks * BLOCK < 3 * RATE) shown = e.recordedNow(voice);      // half of the section
            e.audioCallback(out.data(), BLOCK);
            // The microphone hears a ramp that tells the time
            for (int i = 0; i < BLOCK; ++i) { in[size_t(i)] = float(blocks * BLOCK + i) / float(4 * RATE * 2); heard.push_back(out[size_t(i) * 2]); }
            e.captureCallback(in.data(), BLOCK);
        }
        e.stop();
        e.setRecordArmed(false, 0);
        e.setInputChannels(0);
        e.setRecordingsDir({});
        const auto back = [&](const char* key, const QVariant& v) { if (v.isValid()) settings.setValue(key, v); else settings.remove(key); };
        back("recording/punch", punch);
        back("recording/punchBars", bars);
        b.check(early && std::abs(blocks * BLOCK - 4.5 * RATE) < 2 * BLOCK, "punch: the song starts a bar before, and ends a beat after");
        b.check(shown.size() > 40 && shown.front().tick >= 2 * TICKS_PER_BAR && std::abs(shown.back().tick - 2.5 * TICKS_PER_BAR) < 24 && std::abs(shown.back().level - 3.f / 8) < 0.01f && e.recordedNow(voice).empty() && !e.heardNothing(), "what is recorded is shown as it comes, where it is sung");
        b.check(level(heard, 1000, size_t(RATE)) > 0.2f && level(heard, size_t(2.1 * RATE), size_t(3.9 * RATE)) < 0.01f && level(heard, size_t(4.1 * RATE), size_t(4.4 * RATE)) > 0.2f, "punch: the old phrase is not heard while it is sung again");
        std::vector<const Clip*> clips;
        for (const Clip& c : p.clips) if (c.track == voice) clips.push_back(&c);
        std::sort(clips.begin(), clips.end(), [](const Clip* x, const Clip* y) { return x->start < y->start; });
        b.check(clips.size() == 3 && clips[0]->length == 2 * TICKS_PER_BAR && clips[1]->start == 2 * TICKS_PER_BAR && clips[1]->length == TICKS_PER_BAR && clips[2]->start == 3 * TICKS_PER_BAR && clips[2]->offset == 3 * TICKS_PER_BAR && clips[1]->audioPath != flat && clips[1]->offset == TICKS_PER_BAR, "punch: only the section is replaced, what was sung before stays under its edge");
        p.looping = false;
        const Stereo again = b.play(int(6 * RATE));
        const float sung = float(2.5 * RATE / (4 * RATE * 2));     // 2.5 s after the first bar that was heard
        b.check(std::abs(again[size_t(4.5 * RATE)] - sung) < 0.004f && std::abs(again[size_t(3.5 * RATE)] - 0.25f) < 0.01f && std::abs(again[size_t(6 * RATE) - 100] - sung) > 0.02f, "punch: heard where it was sung");
    }
    // A recording is brought to the grid
    {
        Project& p = b.fresh();
        p.looping = false;
        // Hits meant for each eighth at 120 BPM (12000 samples), up to 35 ms early or late
        const int off[] = { 0, 1500, -1200, 900, -1600, 700, 1300, -800, 1600, -400, 1000, -1500, 600, 1200, -900, 300 };
        std::vector<int> hits;
        for (int i = 0; i < 16; ++i) hits.push_back(4000 + i * 12000 + off[i]);
        const QString path = b.sound(QStringLiteral("loose.wav"), 200000, [&](int i) {
            for (const int h : hits) if (i >= h && i < h + 2400) return 0.6f * float((i % 101 * 7919 % 101) - 50) / 50.f * std::exp(-float(i - h) / 500.f);
            return 0.f;
        });
        const SamplePtr s = SampleCache::instance().get(path);
        const auto begins = warp::onsets(*s);
        bool exact = begins.size() == hits.size();
        for (size_t i = 0; exact && i < hits.size(); ++i) exact = std::abs(begins[i] * RATE - hits[i]) < 60;
        b.check(exact, "every hit of a sound is found, where it begins");
        b.audioTrack(p, QStringLiteral("Take"), path, 3);
        Clip& c = p.clips.back();
        c.start = 0;
        c.offset = 16;      // 4000 samples: the first hit is on the beat
        c.tempoSync = false;
        b.check(warp::tighten(c, begins, PPQ / 2, 1, 120) && c.tempoSync && c.warp.size() == 16, "they are put on the grid");
        const auto worst = [&] {
            const Stereo x = b.play(190000);
            double most = 0;
            for (int i = 1; i < 15; ++i) {
                // The middle of what is heard around each eighth, against that of a hit
                double sum = 0, weight = 0;
                for (int k = i * 12000 - 3000; k < i * 12000 + 5000; ++k) { const double e = double(x[size_t(k)]) * x[size_t(k)]; sum += e * k; weight += e; }
                most = std::max(most, std::abs(sum / std::max(1e-9, weight) - i * 12000 - 250));
            }
            return most;
        };
        const double tight = worst();
        p.clips.back().warp.clear();
        const double loose = worst();
        fprintf(stderr, "     off by %.1f ms at most, %.1f ms as recorded\n", tight / 48, loose / 48);
        b.check(tight < 480 && loose > 1200, "and heard there");
        // A double follows the voice it was sung with: early, late, a word less and a word more
        {
            const double lead[] = { 0.5, 0.93, 1.4, 1.95, 2.3, 2.9, 3.35, 3.8 };
            std::vector<double> second;
            for (int i = 0; i < 8; ++i) if (i != 3) second.push_back(lead[i] + (i % 2 ? 0.07 : -0.06));
            second.insert(second.begin() + 5, 3.13);
            Clip a, d;
            a.type = d.type = ClipType::Audio;
            a.tempoSync = d.tempoSync = false;
            a.start = 96; a.offset = 0; a.length = 1000;
            d.start = 120; d.offset = 24; d.length = 900;       // cut at its beginning: in the same place of the song
            const auto guide = warp::placesOf(a, { std::begin(lead), std::end(lead) }, 120);
            const bool done = warp::follow(d, second, guide, 120);
            double most = 0;
            for (int i = 0, k = 0; i < 8; ++i) if (i != 3) { if (k == 5) ++k; most = std::max(most, std::abs(warp::tickAt(d, second[size_t(k++)]) - lead[i] * 192)); }
            fprintf(stderr, "     a double: %d words together, %.2f ticks off at most\n", int(d.warp.size()), most);
            b.check(done && d.warp.size() == 7 && most <= 0.51, "a second voice follows the first one, word by word");
            Clip apart = d;
            apart.warp.clear();
            apart.start += 5000;
            b.check(!warp::follow(apart, second, guide, 120) && apart.warp.empty() , "nothing is moved when they are not sung together");
        }
        Clip k;
        k.type = ClipType::Audio;
        k.sourceBpm = 120;
        k.warp = { { 0.5, 100 }, { 1.0, 180 } };
        bool same = true;
        for (double t = 0; t < 400; t += 3.7) same &= std::abs(warp::tickAt(k, warp::secondsAt(k, t)) - t) < 1e-6;
        warp::add(k, 140);
        b.check(same && k.warp.size() == 3 && std::abs(k.warp[1].in - 0.75) < 1e-9, "a point that is added changes nothing");
        warp::move(k, 1, 5000);
        b.check(k.warp[1].tick < k.warp[2].tick && k.warp[1].tick > k.warp[0].tick, "a point stays between its neighbours");
        sampling::setClipTempo(k, 60);
        b.check(k.warp[0].tick == 50, "the tempo of the loop takes them along");
        p.clips.push_back(k);
        Project saved;
        b.check(saved.fromJson(p.toJson()) && saved.clips.back().warp.size() == 3 && saved.clips.back().warp[0].in == 0.5, "they are saved");
        p.clips.pop_back();
    }
    // The tempo changes on the way
    {
        const TempoMap map(120, { { 384, 60, false }, { 768, 90, true }, { 1536, 180, false } });
        bool back = true, grows = true;
        for (double t = -100; t < 2500; t += 7.3) { back &= std::abs(map.tickAt(map.secondsAt(t)) - t) < 1e-6; grows &= map.secondsAt(t + 7.3) > map.secondsAt(t); }
        b.check(back && grows, "ticks to seconds, and back");
        b.check(std::abs(map.secondsAt(384) - 2) < 1e-9 && std::abs(map.secondsAt(768) - 6) < 1e-9 && map.bpmAt(1152) == 135 && map.bpmAt(1600) == 180, "tempo by tempo");
        double sum = 0;
        for (int i = 0; i < 76800; ++i) sum += 0.01 * 60 / (PPQ * map.bpmAt(768 + (i + 0.5) * 0.01));
        b.check(std::abs(map.secondsBetween(768, 1536) - sum) < 1e-6, "a glide lasts as long as it should");

        Project& p = b.fresh();
        p.looping = false;
        p.tempos = { { 384, 60, false }, { 768, 90, true }, { 1536, 180, false } };
        const int track = p.addTrack(TrackKind::Instrument, InstrumentType::Sampler, QStringLiteral("Hat")).id;
        p.track(track)->volume = Bench::unity();
        p.track(track)->samplePath = b.sound(QStringLiteral("tempo hit.wav"), 100, [](int i) { return i == 50 ? 0.5f : 0.f; });
        const int clip = p.addNoteClip(track, 0, 6 * TICKS_PER_BAR, TICKS_PER_BAR).id;
        for (int i = 0; i < 16; ++i) { Note n; n.start = i * TICKS_PER_STEP; n.length = 12; n.velocity = 1.f; p.pattern(p.clip(clip)->patternId)->notes.push_back(n); }
        const auto hits = peaks(b.play(int(map.secondsAt(6 * 384) * RATE)), 0.2f);
        double off = 0;
        for (size_t i = 0; i < hits.size(); ++i) off = std::max(off, std::abs(hits[i] - 50 - map.secondsAt(double(i) * TICKS_PER_STEP) * RATE));
        b.check(hits.size() == 96 && off <= 2, "every note, once, at its time");
        p.looping = true;
        p.loopStart = 192;
        p.loopEnd = 960;
        b.start();
        b.app.engine().setPosition(192);
        const auto round = peaks(b.listen(int(map.secondsBetween(192, 960) * RATE) * 3), 0.2f);
        b.app.engine().stop();
        b.check(round.size() >= 95 && round.size() <= 97 && std::abs(round[32] - round[0] - map.secondsBetween(192, 960) * RATE) < 3, "the loop section goes round at its tempos");

        // A voice is not touched; a loop follows
        Project& q = b.fresh();
        q.looping = false;
        const auto wave = [](int i) { return 0.4f * float(std::sin(i * 0.03)) * (i < 480000 ? 1.f : 0.f); };
        b.audioTrack(q, QStringLiteral("Voice"), b.sound(QStringLiteral("voice.wav"), 480000, wave), 8);
        const Stereo plain = b.play(400000);
        q.tempos = { { 384, 90, true }, { 1152, 70, false } };
        q.clips.back().length = 10 * TICKS_PER_BAR;
        const Stereo changed = b.play(400000);
        float differs = 0;
        for (size_t i = 0; i < 380000; ++i) differs = std::max(differs, std::abs(plain[i] - changed[i]));
        b.check(differs < 1e-4f && level(changed, 1000, 200000) > 0.3f, "a voice is the same whatever the tempo");
        {
            // Cut in two, it does not jump
            auto g = q.lock();
            clips::split(q, q.clips.back().id, 700);
        }
        const Stereo cut = b.play(400000);
        const size_t seam = size_t(q.tempoMap().secondsAt(700) * RATE);
        differs = 0;
        for (size_t i = seam + 400; i < 380000; ++i) differs = std::max(differs, std::abs(plain[i] - cut[i]));
        b.check(differs < 1e-3f, "cut in two after a change of tempo, it goes on");

        Project& r = b.fresh();
        r.looping = false;
        r.tempos = { { 384, 100, true }, { 1152, 160, false } };
        // Noise bursts on each beat of a loop at 120
        const QString beats = b.sound(QStringLiteral("beats.wav"), 16 * 24000, [](int i) { const int k = i % 24000; return k < 300 ? 0.6f * float((i % 101 * 7919 % 101) - 50) / 50.f : 0.f; });
        b.audioTrack(r, QStringLiteral("Loop"), beats, 4);
        r.clips.back().tempoSync = true;
        r.clips.back().sourceBpm = 120;
        const Stereo loop = b.play(int(r.tempoMap().secondsAt(1536) * RATE));
        int onTime = 0;
        for (int k = 1; k < 16; ++k) {
            const size_t at = size_t(r.tempoMap().secondsAt(k * PPQ) * RATE);
            onTime += level(loop, at > 1200 ? at - 1200 : 0, at + 1500) > 0.1f && level(loop, at + 6000, at + 9000) < 0.05f;
        }
        fprintf(stderr, "     %d beats of 15 on time\n", onTime);
        b.check(onTime == 15, "a loop follows the tempo, even while it glides");

        // Edits of the song keep the tempos where they belong
        Project s;
        s.clear();
        s.addNoteClip(s.addTrack(TrackKind::Instrument, InstrumentType::Synth, QStringLiteral("Tune")).id, 0, 8 * 384);
        s.tempos = { { 2 * 384, 90, false }, { 4 * 384, 150, false } };
        arranging::duplicateTime(s, 384, 3 * 384);
        b.check(s.tempoAt(3 * 384) == 120 && s.tempoAt(4 * 384) == 90 && s.tempoAt(5 * 384) == 90 && s.tempoAt(6 * 384) == 150, "duplicated bars bring their tempo");
        arranging::removeTime(s, 3 * 384, 5 * 384);
        b.check(s.tempoAt(2 * 384) == 90 && s.tempoAt(3 * 384) == 90 && s.tempoAt(4 * 384) == 150, "deleted bars leave the others as they were");
        Project saved;
        b.check(saved.fromJson(s.toJson()) && saved.tempos == s.tempos, "changes of tempo are saved");
    }
    // The metronome counts the bars of the song
    {
        const auto clicks = [&](TimeSignature meter) {
            Project& p = b.fresh();
            p.meter = meter;
            p.loopEnd = 2 * meter.barTicks();
            b.app.engine().setMetronome(true);
            const Stereo x = b.play(p.loopEnd * 250);       // 250 samples a tick
            b.app.engine().setMetronome(false);
            int count = 0;
            for (int t = 0; t < p.loopEnd; t += meter.beatTicks()) count += level(x, t * 250, t * 250 + 400) > 0.02;
            return std::pair(count, level(x, 0, 400) / level(x, meter.beatTicks() * 250, meter.beatTicks() * 250 + 400));
        };
        const auto waltz = clicks({ 3, 4 }), sway = clicks({ 6, 8 });
        b.check(waltz.first == 6, "3/4: three clicks to a bar");
        b.check(sway.first == 12 && sway.second > 1.8, "6/8: six clicks, those between the beats softer");
        // Its sounds, its volume, and what is between the beats
        AudioEngine& e = b.app.engine();
        const auto usual = e.click();
        bool heard = true;
        for (int sound = 0; sound < AudioEngine::Click::SoundCount; ++sound) {
            const auto bar = [&](float volume, bool halves) {
                b.fresh();
                e.setClick({ sound, volume, halves, false, 1 });
                e.setMetronome(true);
                const Stereo x = b.play(96000);
                e.setMetronome(false);
                return x;
            };
            const Stereo soft = bar(0.25f, false), loud = bar(1, true);
            const float first = level(loud, 0, 400);
            heard &= first > 0.2f && first < 1 && std::abs(level(soft, 0, 400) / first - 0.25f) < 0.06f && level(loud, 12000, 12400) > 0.03f && level(loud, 12000, 12400) < first * 0.6f && level(soft, 12000, 23000) < 0.002f;
        }
        b.check(heard, "each sound of the metronome, at the volume that is asked, and between the beats");
        b.fresh();
        e.setClick({ 0, 0.5f, false, true, 1 });
        e.setMetronome(true);
        const float quiet = level(b.play(48000), 0, 48000);
        e.setMetronome(false);
        b.check(quiet == 0, "a metronome that waits for a recording");
        // Over the song, not in it: the master does nothing to it, and its meters do not see it
        {
            Project& p = b.fresh();
            { auto g = p.lock(); p.master.volume = 0; }
            e.setClick({ 0, 0.5f, false, false, 1 });
            e.setMetronome(true);
            const Stereo over = b.play(48000);
            e.setMetronome(false);
            b.check(level(over, 0, 400) > 0.1f && e.trackPeak(MASTER_ID, 0) == 0, "the metronome is not part of the mix");
        }
        e.setClick(usual);
    }
    // Takes recorded over a loop: a file with one level per pass, that began half a bar into the section
    {
        Project& p = b.fresh();
        p.loopStart = TICKS_PER_BAR;
        p.loopEnd = 2 * TICKS_PER_BAR;
        const int track = p.addTrack(TrackKind::Audio, InstrumentType::Sampler, QStringLiteral("Voice")).id;
        p.track(track)->volume = Bench::unity();
        const QString file = b.sound(QStringLiteral("takes.wav"), 48000 + 3 * 96000 + 5000, [](int i) { return i < 48000 ? 0.1f : 0.1f * float(2 + (i - 48000) / 96000); });
        const double ticks = (48000 + 3 * 96000 + 5000) * (120.0 * PPQ / (60.0 * RATE));
        const int id = takes::place(p, track, { file, TICKS_PER_BAR + TICKS_PER_BAR / 2, ticks, p.loopStart, p.loopEnd, 4 });
        const auto clip = [&]() -> Clip& { return *p.clip(id); };
        b.check(clip().takes == 4 && clip().take == 3 && clip().start == p.loopStart && clip().length == TICKS_PER_BAR, "each pass of a loop is a take");
        const auto heard = [&](double from, double to) {
            const Stereo x = b.play(96000);
            return level(x, size_t(from * 96000), size_t(to * 96000));
        };
        const auto play = [&](double from, double to) { p.looping = true; return heard(from, to); };
        bool ok = true;
        for (int i = 3; i >= 0; --i) { takes::choose(clip(), i); ok &= std::abs(play(0.6, 0.9) - 0.1f * float(i + 1)) < 1e-3f; }
        b.check(ok, "choosing a take plays it");
        b.check(play(0.1, 0.45) < 1e-4f, "nothing before the first pass began");
        takes::choose(clip(), 1);
        const int right = clips::split(p, id, p.loopStart + TICKS_PER_BAR / 2);
        takes::choose(*p.clip(right), 2);
        b.check(std::abs(play(0.1, 0.45) - 0.2f) < 1e-3f && std::abs(play(0.6, 0.9) - 0.3f) < 1e-3f, "a cut clip takes the best of each pass");
        Project back;
        back.fromJson(p.toJson());
        b.check(back.clips.back().takes == 4 && back.clips.back().take == 2 && back.clips.back().offset == p.clip(right)->offset, "takes are saved");
        const int other = p.addTrack(TrackKind::Audio, InstrumentType::Sampler, QStringLiteral("Other")).id;
        const int once = takes::place(p, other, { file, 10, 5000, 0, TICKS_PER_BAR, 0 });
        b.check(p.clip(once)->takes == 1 && p.clip(once)->start == 10 && p.clip(once)->length == 5000, "a recording without a loop is one clip");
    }
    // Sung again at the same place: another take, in another file
    {
        Project& p = b.fresh();
        p.looping = false;
        const int track = p.addTrack(TrackKind::Audio, InstrumentType::Sampler, QStringLiteral("Voice")).id;
        p.track(track)->volume = Bench::unity();
        const auto flat = [&](const char* name, float bars, float value) { return b.sound(QString::fromLatin1(name), int(bars * 96000), [value](int) { return value; }); };
        const QString first = flat("again1.wav", 4, 0.1f), second = flat("again2.wav", 2, 0.2f), third = flat("again3.wav", 3, 0.3f);
        const auto heard = [&] {
            const Stereo x = b.play(6 * 96000);
            QString s;
            for (int i = 0; i < 6; ++i) s += QString::number(int(std::lround(level(x, size_t((i + 0.3) * 96000), size_t((i + 0.7) * 96000)) * 10)));
            return s;
        };
        const int one = takes::place(p, track, { first, 0, 4.0 * TICKS_PER_BAR, 0, 0, 0 });
        const bool alone = p.clip(one)->takes == 1 && p.clip(one)->sung.empty();
        const QString before = heard();
        const int two = takes::place(p, track, { second, TICKS_PER_BAR, 2.0 * TICKS_PER_BAR, 0, 0, 0 });
        const QString middle = heard();
        b.check(alone && before == QStringLiteral("111100") && middle == QStringLiteral("122100") && p.clip(two)->takes == 2, "sung again: the new one is heard, and only it");
        const Stereo joint = b.play(6 * 96000);
        float least = 1, most = 0;
        for (size_t i = 9600; i < 4 * 96000 - 9600; ++i) { least = std::min(least, joint[i]); most = std::max(most, joint[i]); }
        if (least <= 0.08f || most >= 0.23f) fprintf(stderr, "     between %.3f and %.3f\n", double(least), double(most));
        b.check(least > 0.08f && most < 0.23f, "without a hole or a bump at the joints");
        const int three = takes::place(p, track, { third, 2 * TICKS_PER_BAR, 3.0 * TICKS_PER_BAR, 0, 0, 0 });
        const auto all = takes::passage(p, three);
        b.check(heard() == QStringLiteral("123330") && all.count == 3 && all.from == 0 && all.to == 5 * TICKS_PER_BAR, "a third time, longer: the passage goes on");
        // The first one again, everywhere it was sung, then a bar of the third
        const auto length = [&](const Clip& c) { return int(std::lround(SampleCache::instance().get(c.audioPath)->seconds() * 2 * PPQ)); };
        const int back = takes::use(p, three, 0, 5 * TICKS_PER_BAR, 0, length);
        const QString old = heard();
        p.clip(back)->voice = { { 0, 1, 60, 61, 0 } };
        const int last = takes::use(p, back, 3 * TICKS_PER_BAR, 4 * TICKS_PER_BAR, 2, length);
        b.check(old == QStringLiteral("111100") && heard() == QStringLiteral("111300") && p.clip(last)->audioPath == third && p.clip(last)->voice.empty(), "every take can be heard again, what was corrected in one stays with it");
        takes::choose(*p.clip(last), 0);
        b.check(p.clip(last)->audioPath == first && p.clip(last)->voice.size() == 1, "and comes back with it");
        takes::choose(*p.clip(last), 1);
        Project copy;
        copy.fromJson(p.toJson());
        const Clip *a1 = p.clip(last), *b1 = copy.clip(last);
        b.check(b1 && b1->takes == 3 && b1->take == 1 && b1->sung.size() == 3 && b1->audioPath == second && b1->offset == a1->offset && b1->sung[0].voice.size() == 1 && copy.referencedFiles().contains(third), "they are saved, with their files");
        // Two phrases, and one long take over both
        p.clips.clear();
        takes::place(p, track, { second, 0, 2.0 * TICKS_PER_BAR, 0, 0, 0 });
        takes::place(p, track, { third, 3 * TICKS_PER_BAR, 3.0 * TICKS_PER_BAR, 0, 0, 0 });
        const QString phrases = heard();
        const int over = takes::place(p, track, { first, TICKS_PER_BAR, 4.0 * TICKS_PER_BAR, 0, 0, 0 });
        const QString covered = heard();
        takes::use(p, over, 3 * TICKS_PER_BAR, 5 * TICKS_PER_BAR, 1, length);
        b.check(phrases == QStringLiteral("220333") && covered == QStringLiteral("211113") && heard() == QStringLiteral("211333"), "over two phrases: each of them comes back where it was");
        // Passes over a loop, twice
        p.clips.clear();
        const QString passes = b.sound(QStringLiteral("again4.wav"), 3 * 96000, [](int i) { return 0.1f * float(1 + i / 96000); });
        takes::place(p, track, { passes, 0, 3.0 * TICKS_PER_BAR, 0, TICKS_PER_BAR, 2 });
        const int again = takes::place(p, track, { passes, 0, 3.0 * TICKS_PER_BAR, 0, TICKS_PER_BAR, 2 });
        b.check(p.clips.size() == 1 && p.clip(again)->takes == 6 && p.clip(again)->take == 5 && heard() == QStringLiteral("300000"), "a loop recorded again: all of the passes are takes");
        for (int i = 0; i < 80; ++i) takes::place(p, track, { i < 79 ? passes + QString::number(i) : passes, 0, 3.0 * TICKS_PER_BAR, 0, TICKS_PER_BAR, 2 });     // only the last one is heard
        b.check(p.clips.size() == 1 && p.clips.front().takes == 64 && heard() == QStringLiteral("300000"), "there is an end to it");
    }
    // A key hit and released at once (a click on a step) does not ring for ever
    {
        Project& p = b.fresh();
        const int synth = p.addTrack(TrackKind::Instrument, InstrumentType::Synth, QStringLiteral("Synth")).id;
        p.track(synth)->params = defaultValues(instrumentParams(InstrumentType::Synth));
        b.app.notifyChanged(true);
        b.app.engine().prepareOffline(RATE);
        b.listen(4800);
        b.app.engine().liveNote(synth, 60, 0.8f, true);
        b.app.engine().liveNote(synth, 60, 0.f, false);
        b.listen(3 * RATE);
        b.check(level(b.listen(4800), 0, 4800) < 1e-3f, "a note released at once is released");
    }
    // Notes fall on the nearest sample, at any tempo
    {
        Project& p = b.fresh();
        const int track = p.addTrack(TrackKind::Instrument, InstrumentType::Sampler, QStringLiteral("Hat")).id;
        p.track(track)->volume = Bench::unity();
        p.track(track)->samplePath = b.sound(QStringLiteral("hat2.wav"), 100, [](int i) { return i == 50 ? 0.5f : 0.f; });
        const int clip = p.addNoteClip(track, 0, 2 * TICKS_PER_BAR).id;
        for (int i = 0; i < 32; ++i) { Note n; n.start = i * TICKS_PER_STEP; p.pattern(p.clip(clip)->patternId)->notes.push_back(n); }
        p.loopEnd = 2 * TICKS_PER_BAR;
        bool ok = true;
        for (const double bpm : { 97.0, 120.0, 143.7 }) {
            p.bpm = bpm;
            const double step = 60.0 / bpm / 4 * RATE;
            const auto at = peaks(b.play(int(step * 70)), 0.1f);
            ok &= at.size() >= 69;
            for (size_t i = 0; i < at.size(); ++i) ok &= std::abs(at[i] - 50 - double(i) * step) < (i < 32 ? 0.53 : 3.0);
        }
        b.check(ok, "notes are placed to the sample");
    }
    // A frozen track sounds the same, with nothing loaded, until something it plays changes
    {
        Project& p = b.fresh();
        p.loopEnd = 4 * TICKS_PER_BAR;
        const QString hit = b.sound(QStringLiteral("hit.wav"), 9000, [](int i) { return 0.5f * std::sin(float(i) * 0.05f) * std::exp(-float(i) / 2500.f); });
        const int drum = p.addTrack(TrackKind::Instrument, InstrumentType::Sampler, QStringLiteral("Drum")).id;
        p.track(drum)->samplePath = hit;
        const int clip = p.addNoteClip(drum, 0, 4 * TICKS_PER_BAR, TICKS_PER_BAR).id;
        for (int i = 0; i < 5; ++i) { Note n; n.start = i * 72; n.key = 58 + i; p.pattern(p.clip(clip)->patternId)->notes.push_back(n); }
        EffectSlot e;
        e.uid = p.newId();
        e.type = EffectType::Delay;
        e.params = defaultValues(effectParams(e.type));
        p.track(drum)->effects.push_back(e);
        b.addLimiter(p, *p.track(drum));
        b.app.notifyChanged(true);
        b.app.commit(QStringLiteral("test"));
        const Stereo live = b.play(3 * 96000);
        QString err;
        b.check(freeze::track(drum, nullptr, &err) && !p.track(drum)->frozen.isEmpty(), "freeze a track");
        b.check(!b.app.engine().effectPlugin(e.uid), "its effects are unloaded");
        const QString original = p.track(drum)->frozen;
        const Stereo cold = b.play(3 * 96000);
        // the limiter no longer looks ahead: the frozen track is heard sooner
        float worst = 0;
        const int early = 239;
        for (size_t i = 0; i + early < live.size(); ++i) worst = std::max(worst, std::abs(live[i + early] - cold[i]));
        b.check(worst < 1e-3f && level(cold, 0, 96000) > 0.1f, "a frozen track sounds the same");
        p.track(drum)->volume *= 0.8f;
        p.track(drum)->name = QStringLiteral("Drums");
        b.app.commit(QStringLiteral("mix"));
        b.check(!p.track(drum)->frozen.isEmpty(), "its fader and its name can change");
        const QString folder = b.dir.filePath(QStringLiteral("frozen project"));
        ProjectStore::collectSamples(p, folder);
        b.app.commit(QStringLiteral("saved"));
        b.check(p.track(drum)->frozen.startsWith(folder), "the recording is kept with the project");
        const QString saved = folder + QStringLiteral("/Frozen.hstudio");
        b.check(b.app.saveProject(saved, &err) && b.app.openProject(saved, &err) && !p.track(drum)->frozen.isEmpty(), "it is still frozen when the project is opened again");
        {
            QFile::remove(original);
            QFile::rename(p.track(drum)->frozen, folder + QStringLiteral("/gone.wav"));
            b.check(b.app.openProject(saved, &err) && p.track(drum)->frozen.isEmpty() && files::missing(p).isEmpty(), "a lost recording thaws it, without looking for a sound");
            b.check(freeze::track(drum, nullptr, &err), "freeze it again");
        }
        const QString volume = QStringLiteral("tr/%1/vol").arg(drum), setting = QStringLiteral("tr/%1/p/0").arg(drum);
        modulation::addLfo(p, volume);
        b.app.commit(QStringLiteral("lfo"));
        b.check(!p.track(drum)->frozen.isEmpty(), "an LFO on its fader leaves it frozen");
        modulation::addLfo(p, setting);
        b.app.commit(QStringLiteral("lfo"));
        b.check(p.track(drum)->frozen.isEmpty(), "an LFO on its instrument thaws it");
        b.app.undo();
        b.app.undo();
        b.check(!p.track(drum)->frozen.isEmpty() && p.lfos.empty(), "undo freezes it again");
        p.pattern(p.clip(clip)->patternId)->notes[2].key += 3;
        b.app.commit(QStringLiteral("note"));
        b.check(p.track(drum)->frozen.isEmpty() && b.app.engine().effectPlugin(e.uid), "a note that changes thaws it");
        b.app.undo();
        b.check(!p.track(drum)->frozen.isEmpty(), "undo brings the frozen track back");
        b.start();
        b.listen(30000);
        b.app.engine().stop();
        const Stereo end = b.listen(4800);
        b.check(biggestStep(end, 0) < 0.05f && level(end, 2000, 4800) < 1e-3f, "stopping a frozen track makes no click");
    }
    // Notes that repeat while a key is held: on the grid of the song, written there, and gone with the key
    {
        Project& p = b.fresh();
        AudioEngine& e = b.app.engine();
        const int kit = p.addTrack(TrackKind::Instrument, InstrumentType::DrumPads, QStringLiteral("Kit")).id;
        const QString click = b.sound(QStringLiteral("repeat-click.wav"), 400, [](int i) { return i < 40 ? 0.8f : 0.f; });
        { auto g = p.lock(); p.track(kit)->padSamples.clear(); pads::setSound(*p.track(kit), 0, click); p.looping = true; p.loopStart = 0; p.loopEnd = TICKS_PER_BAR; }
        b.start();
        e.stop();
        const auto hits = [](const Stereo& x) { std::vector<int> at; for (size_t i = 0; i < x.size(); ++i) if (std::abs(x[i]) > 0.05f && (at.empty() || int(i) - at.back() > 1000)) at.push_back(int(i)); return at; };
        const int key = pads::keyOf(0);
        b.listen(4800);
        e.setNoteRepeat(TICKS_PER_STEP);
        e.liveNote(kit, key, 0.8f, true, true);
        const auto alone = hits(b.listen(24000));       // 6000 samples from one to the next
        e.liveNote(kit, key, 0.f, false, true);
        const auto after = hits(b.listen(12000));
        bool even = alone.size() == 4;
        for (size_t i = 1; i < alone.size(); ++i) even &= std::abs(alone[i] - alone[i - 1] - 6000) <= 1;
        b.check(even && after.empty(), "a held pad repeats in time, without the song");

        e.setNotesRecorded(true);
        e.play();
        const int before = int(b.listen(3000).size());  // between two steps
        e.takePlayed(true);
        e.liveNote(kit, key, 0.8f, true, true);
        const auto song = hits(b.listen(96000));        // past the end of the loop
        e.pressRepeat(key, 0.3f);
        b.listen(6000);
        e.liveNote(kit, key, 0.f, false, true);
        auto written = e.takePlayed(true);
        const bool pressed = written.size() > 16 && written.back().velocity == 0.3f && written[15].velocity == 0.8f;
        written.resize(std::min<size_t>(written.size(), 16));
        b.check(pressed, "the pressure of the finger is the strength of the next ones");
        e.stop();
        e.setNotesRecorded(false);
        e.setNoteRepeat(0);
        bool grid = song.size() == 16 && written.size() == 16;
        for (size_t i = 0; i < song.size(); ++i) grid &= std::abs(int(std::lround((song[i] + before) / 6000.0)) * 6000 - song[i] - before) <= 2;
        for (const auto& n : written) grid &= std::fmod(n.start, TICKS_PER_STEP) == 0 && n.start < TICKS_PER_BAR;
        if (!grid) for (size_t i = 0; i < std::max(song.size(), written.size()); ++i) fprintf(stderr, "     %d, written at %g, pass %d\n", i < song.size() ? song[i] : -1, i < written.size() ? written[i].start : -1, i < written.size() ? written[i].pass : -1);
        b.check(grid && !written.empty() && written.back().pass == 1, "and on the grid of the song, across its loop, written where it is heard");
        e.liveNote(kit, key, 0.8f, true, true);
        const auto once = hits(b.listen(24000));
        e.liveNote(kit, key, 0.f, false, true);
        b.check(once.size() == 1, "once, when it does not repeat");
    }
    // A pad on a track of its own: the same song, its effects for it alone, and it follows its pad
    {
        Project& p = b.fresh();
        const int kit = p.addTrack(TrackKind::Instrument, InstrumentType::DrumPads, QStringLiteral("Kit")).id;
        const QString low = b.sound(QStringLiteral("low.wav"), 20000, [](int i) { return 0.4f * std::sin(float(i) * 0.02f); });
        const QString high = b.sound(QStringLiteral("high.wav"), 20000, [](int i) { return 0.2f * std::sin(float(i) * 0.3f); });
        {
            auto g = p.lock();
            Track& t = *p.track(kit);
            t.padSamples.clear();
            pads::setSound(t, 0, low);
            pads::setSound(t, 2, high);
            Clip& c = p.addNoteClip(kit, 0, TICKS_PER_BAR, TICKS_PER_BAR);
            Pattern& pat = *p.pattern(c.patternId);
            for (int i = 0; i < 4; ++i) { Note n; n.start = i * 96 + 7; n.length = 24; n.key = pads::keyOf(i % 2 ? 2 : 0); pat.notes.push_back(n); }
        }
        const auto listen = [&] { b.app.engine().stop(); b.listen(4800); return b.play(90000); };
        const Stereo together = listen();
        int own = 0;
        {
            auto g = p.lock();
            own = outputs::add(p, kit, 3, QStringLiteral("High"));
            p.track(own)->volume = p.track(kit)->volume;
        }
        const Stereo apart = listen();
        float off = 0;
        for (size_t i = 0; i < 90000; ++i) off = std::max(off, std::abs(together[i] - apart[i]));
        { auto g = p.lock(); p.track(own)->muted = true; }
        const Stereo without = listen();
        const size_t second = size_t((96 + 7) * 250) + 200;
        b.check(level(together, 0, 90000) > 0.1f && off < 1e-6f && level(without, second, second + 15000) == 0 && level(without, 2000, 18000) > 0.1f, "a pad on a track of its own");
        { auto g = p.lock(); pads::swap(p, kit, 2, 5); }
        b.check(p.track(own)->outputPair == 6 && level(listen(), second, second + 15000) == 0, "its track follows a pad that moves");
        { auto g = p.lock(); p.track(own)->muted = false; p.track(kit)->muted = true; }
        b.check(level(listen(), 0, 90000) == 0, "the kit is silenced with all its pads");
    }
    // A plugin that is heard on other tracks too is not frozen: they would be silent
    {
        Project& p = b.fresh();
        const int synth = p.addTrack(TrackKind::Instrument, InstrumentType::Synth, QStringLiteral("Drums")).id;
        Track& other = p.addTrack(TrackKind::Bus, InstrumentType::Synth, QStringLiteral("Snare"));
        other.outputOf = synth;
        other.outputPair = 1;
        b.app.notifyChanged(true);
        QString err;
        b.check(!freeze::track(synth, nullptr, &err) && !err.isEmpty() && p.track(synth)->frozen.isEmpty(), "a plugin with other outputs is not frozen");
    }
    // Buses that go round in circles: in a file, and between a send of an earlier mix and the output of today
    {
        Project& p = b.fresh();
        const int one = b.bus(p, QStringLiteral("One")), two = b.bus(p, QStringLiteral("Two"));
        const int first = mixes::add(p) ? p.mixes.front().id : 0;
        mixes::go(p, first);
        p.track(one)->sends.push_back({ two, 0.5f });
        mixes::go(p, p.mixes.back().id);
        p.track(one)->sends.clear();
        p.track(two)->output = one;
        mixes::go(p, first);
        b.check(!p.leadsTo(p.track(two)->output, two) && (p.track(one)->sends.empty() || !p.leadsTo(two, one)), "going back to a mix makes no circle");
        p.mixes.clear();
        p.track(one)->sends.clear();
        p.track(one)->output = two;
        p.track(two)->output = one;
        Project back;
        b.check(back.fromJson(p.toJson()) && back.track(one)->output == two && back.track(two)->output == MASTER_ID, "a file whose buses go round in circles is opened without them");
    }
    // A track above 0 dB, exported by itself, is not cut
    {
        Project& p = b.fresh();
        const int loud = b.audioTrack(p, QStringLiteral("Loud"), b.sound(QStringLiteral("loud.wav"), 96000, [](int i) { return 0.95f * std::sin(float(i) * 0.05f); }));
        p.track(loud)->volume = 1.f;
        b.app.notifyChanged(true);
        AudioEngine::ExportOptions o;
        o.part = AudioEngine::ExportOptions::Part::Section;
        o.stemsDir = b.dir.filePath(QStringLiteral("loud stems"));
        QString err;
        b.app.engine().exportSong(o, nullptr, &err);
        const SamplePtr s = SampleCache::decodeFile(QDir(o.stemsDir).filePath(QStringLiteral("01 - Loud.wav")), RATE);
        float most = 0;
        if (s) for (float v : s->left) most = std::max(most, std::abs(v));
        b.check(most > 1.2f, "a track above 0 dB is not cut when it is exported by itself");
    }
    // The files of the takes that are not heard change nothing to a frozen track
    {
        Project& p = b.fresh();
        const QString one = b.sound(QStringLiteral("one.wav"), 96000, [](int i) { return 0.3f * std::sin(float(i) * 0.04f); }), two = b.sound(QStringLiteral("two.wav"), 96000, [](int i) { return 0.3f * std::sin(float(i) * 0.06f); });
        const int voice = b.audioTrack(p, QStringLiteral("Voice"), one);
        takes::Recording again;
        again.path = two;
        again.length = TICKS_PER_BAR;
        again.loopEnd = TICKS_PER_BAR;
        const int clip = takes::place(p, voice, again);
        const QString before = freeze::fingerprint(p, voice);
        const bool kept = p.clip(clip) && p.clip(clip)->sung.size() == 2;
        if (kept) p.clip(clip)->sung[0].path = QStringLiteral("elsewhere.wav");
        b.check(kept && freeze::fingerprint(p, voice) == before, "a track stays frozen when the files of its other takes are moved");
        if (kept) { p.clip(clip)->sung[0].path = one; takes::choose(*p.clip(clip), 0); }
        b.check(freeze::fingerprint(p, voice) != before, "and not when another take is chosen");
    }
    // Automation waits for the sound it changes, when a plugin needs time: on the track itself, on
    // another one, and when the loop comes back
    {
        const auto heard = [&](int where, bool looped) {
            Project& p = b.fresh();
            const QString file = b.sound(QStringLiteral("steady.wav"), 4 * 96000, [](int i) { return 0.5f * std::sin(float(i) * 0.05f); });
            const int steady = b.audioTrack(p, QStringLiteral("Steady"), file, 2), other = b.bus(p, QStringLiteral("Other"));
            EffectSlot e;
            e.uid = p.newId();
            for (const EffectType type : nativeEffects()) if (effectName(type) == QStringLiteral("Singer")) e.type = type;     // two hundredths of a second and more
            e.params = defaultValues(effectParams(e.type));
            for (size_t i = 0; i < e.params.size(); ++i) if (effectParams(e.type)[i].name == QStringLiteral("Mix")) e.params[i] = 0;
            if (where) p.track(where == 1 ? steady : other)->effects.push_back(e);
            Clip c;
            c.id = p.newId();
            c.type = ClipType::Automation;
            c.track = steady;
            c.paramId = QStringLiteral("tr/%1/vol").arg(steady);
            c.length = TICKS_PER_BAR;
            c.points = { { 0, 0.f, 0, true }, { 96, Bench::unity(), 0, true }, { 288, 0.f, 0, true } };
            p.clips.push_back(c);
            p.loopEnd = TICKS_PER_BAR;
            b.app.notifyChanged(true);
            std::vector<float> L, R;
            if (looped) {
                b.start();
                const Stereo all = b.listen(3 * 96000);
                b.app.engine().stop();
                return std::vector<float>(all.begin(), all.end());
            }
            AudioEngine::ExportOptions o;
            o.part = AudioEngine::ExportOptions::Part::Section;
            o.bits = 32;
            o.tailSeconds = 0.1;
            o.wavPath = b.dir.filePath(QStringLiteral("late.wav"));
            QString err;
            b.app.engine().exportSong(o, nullptr, &err);
            QFile f(o.wavPath);
            f.open(QIODevice::ReadOnly);
            const QByteArray raw = f.readAll().mid(44);
            std::vector<float> out(size_t(raw.size()) / sizeof(float));
            std::memcpy(out.data(), raw.constData(), out.size() * sizeof(float));
            for (size_t i = 0; i * 2 < out.size(); ++i) out[i] = out[i * 2];
            out.resize(out.size() / 2);
            return out;
        };
        // Where it is heard, a few samples more or less: the gains slide within a block
        const auto places = [](const std::vector<float>& x) {
            std::vector<int> at;
            bool loud = false;
            for (size_t i = 0; i + 256 < x.size(); i += 32) {
                float m = 0;
                for (size_t k = i; k < i + 256; ++k) m = std::max(m, std::abs(x[k]));
                if (loud != (m > 0.25f)) { loud = !loud; at.push_back(int(i)); }
            }
            return at;
        };
        const auto same = [](const std::vector<int>& a, const std::vector<int>& b, int shift) {
            if (a.size() != b.size() || a.size() < 2) return false;
            for (size_t i = 0; i < a.size(); ++i) if (std::abs(a[i] + shift - b[i]) > 300) return false;
            return true;
        };
        const auto alone = places(heard(0, false)), itself = places(heard(1, false)), beside = places(heard(2, false));
        fprintf(stderr, "     from %d to %d, %d to %d, %d to %d\n", alone.empty() ? 0 : alone[0], alone.empty() ? 0 : alone.back(), itself.empty() ? 0 : itself[0], itself.empty() ? 0 : itself.back(), beside.empty() ? 0 : beside[0], beside.empty() ? 0 : beside.back());
        b.check(same(alone, itself, 0) && same(alone, beside, 0), "automation waits for the sound of a plugin that needs time");
        const auto live = places(heard(0, true)), lateLive = places(heard(1, true));
        const int wait = live.empty() || lateLive.empty() ? 0 : lateLive[0] - live[0];
        b.check(wait > 900 && live.size() == 6 && same(live, lateLive, wait), "each time the loop comes back");
    }
    // A compressor that listens to a kick whose plugins need time ducks at the same moment of the song:
    // the kick above it or below, alone or through a bus, and two tracks that listen to each other
    {
        const auto mix = [&](bool late, bool below, bool bus, bool both) {
            Project& p = b.fresh();
            const QString steady = b.sound(QStringLiteral("held.wav"), 4 * 96000, [](int i) { return 0.4f * std::sin(float(i) * 0.05f); });
            const QString hits = b.sound(QStringLiteral("hits.wav"), 4 * 96000, [](int i) { const int k = i % 24000; return k < 6000 ? 0.7f * std::sin(float(k) * 0.01f) * (1.f - float(k) / 6000.f) : 0.f; });
            int pad = 0;
            if (below) pad = b.audioTrack(p, QStringLiteral("Pad"), steady, 2);
            const int kick = b.audioTrack(p, QStringLiteral("Kick"), hits, 2);
            if (!below) pad = b.audioTrack(p, QStringLiteral("Pad"), steady, 2);
            int heard = kick;
            if (bus) { heard = b.bus(p, QStringLiteral("Drums")); p.track(kick)->output = heard; }
            const auto duck = [&](int track, int from) {
                EffectSlot e;
                e.uid = p.newId();
                e.type = EffectType::Compressor;
                e.params = defaultValues(effectParams(e.type));
                e.params[0] = -30.f;
                e.params[1] = 8.f;
                e.params[size_t(sidechainParam(e.type))] = float(p.trackNumber(from));
                p.track(track)->effects.push_back(e);
            };
            duck(pad, heard);
            if (both) duck(kick, pad);
            if (late) {
                EffectSlot e;
                e.uid = p.newId();
                for (const EffectType type : nativeEffects()) if (effectName(type) == QStringLiteral("Singer")) e.type = type;
                e.params = defaultValues(effectParams(e.type));
                for (size_t i = 0; i < e.params.size(); ++i) if (effectParams(e.type)[i].name == QStringLiteral("Mix")) e.params[i] = 0;
                p.track(kick)->effects.push_back(e);
            }
            b.app.notifyChanged(true);
            AudioEngine::ExportOptions o;
            o.part = AudioEngine::ExportOptions::Part::Section;
            o.bits = 32;
            o.tailSeconds = 0;
            o.wavPath = b.dir.filePath(QStringLiteral("duck.wav"));
            QString err;
            b.app.engine().exportSong(o, nullptr, &err);
            QFile f(o.wavPath);
            f.open(QIODevice::ReadOnly);
            const QByteArray raw = f.readAll().mid(44);
            std::vector<float> out(size_t(raw.size()) / sizeof(float));
            std::memcpy(out.data(), raw.constData(), out.size() * sizeof(float));
            return out;
        };
        const auto x = mix(false, false, false, false);
        const auto apart = [&](bool late, bool below, bool bus) {
            const auto y = mix(late, below, bus, false);
            double off = 0, loud = 1e-9;
            for (size_t i = 0; i < std::min(x.size(), y.size()); ++i) { off += std::pow(double(x[i]) - double(y[i]), 2); loud += std::pow(double(x[i]), 2); }
            return x.empty() || x.size() != y.size() ? 1.0 : std::sqrt(off / loud);
        };
        double most = 0;
        for (const bool late : { false, true }) for (int way = 0; way < 3; ++way) {
            const double part = apart(late, way == 1, way == 2);
            fprintf(stderr, "     apart by %.3f %%\n", part * 100);
            most = std::max(most, part);
        }
        b.check(most < 0.002, "a sidechain is in time when the plugins of its source need time");
        const auto circle = mix(true, false, false, true);
        float peak = 0;
        for (float v : circle) peak = std::max(peak, std::isfinite(v) ? std::abs(v) : 99.f);
        b.check(peak > 0.1f && peak < 2.f && b.app.engine().latencyOfMix() < 12000, "two tracks that listen to each other do not wait for ever");
    }
    // A bus that drives a compressor is louder: the frozen track it ducks is not the same any more
    {
        Project& p = b.fresh();
        const int bass = p.addTrack(TrackKind::Instrument, InstrumentType::Sampler, QStringLiteral("Bass")).id;
        const int kick = p.addTrack(TrackKind::Instrument, InstrumentType::Sampler, QStringLiteral("Kick")).id;
        const int bus = p.addTrack(TrackKind::Bus, InstrumentType::Sampler, QStringLiteral("Trigger")).id;
        p.track(kick)->sends.push_back({ bus, 0.5f });
        EffectSlot e;
        e.uid = p.newId();
        e.type = EffectType::Compressor;
        e.params = defaultValues(effectParams(e.type));
        e.params[size_t(sidechainParam(e.type))] = 3.f;     // the bus is the third track
        p.track(bass)->effects.push_back(e);
        const QString before = freeze::fingerprint(p, bass);
        p.track(kick)->sends[0].level = 0.9f;
        b.check(freeze::fingerprint(p, bass) != before, "a frozen track notices what is sent to the bus that ducks it");
    }
    // Drum pads stay frozen when saving moves their sounds into the project
    {
        Project& p = b.fresh();
        const int drums = p.addTrack(TrackKind::Instrument, InstrumentType::DrumPads, QStringLiteral("Pads")).id;
        p.track(drums)->params = defaultValues(instrumentParams(InstrumentType::DrumPads));
        pads::setSound(*p.track(drums), 0, b.sound(QStringLiteral("pad.wav"), 4800, [](int i) { return std::sin(float(i) * 0.05f); }));
        Note n;
        n.key = pads::keyOf(0);
        p.pattern(p.addNoteClip(drums, 0, TICKS_PER_BAR).patternId)->notes = { n };
        b.app.notifyChanged(true);
        b.app.commit(QStringLiteral("test"));
        QString err;
        const bool frozen = freeze::track(drums, nullptr, &err);
        ProjectStore::collectSamples(p, b.dir.filePath(QStringLiteral("pads project")));
        b.app.commit(QStringLiteral("saved"));
        b.check(frozen && !p.track(drums)->frozen.isEmpty(), "drum pads stay frozen when the project is saved");
    }
    // The sound goes on while something is added, moved or removed: loading a plugin takes time
    {
        const auto listenThrough = [&](const std::function<void(Project&, int)>& change, bool delayed) {
            Project& p = b.fresh();
            p.loopEnd = 4 * TICKS_PER_BAR;
            std::vector<int> ids;
            for (int i = 0; i < 3; ++i) {
                const QString file = b.sound(QStringLiteral("on%1.wav").arg(i), 4 * 96000, [i](int k) { return 0.2f * std::sin(float(k) * (0.01f + 0.013f * float(i))); });
                ids.push_back(b.audioTrack(p, QStringLiteral("On %1").arg(i), file, 4));
            }
            if (delayed) {      // the two others wait for this one
                EffectSlot e;
                e.uid = p.newId();
                e.type = EffectType::Limiter;
                e.params = defaultValues(effectParams(e.type));
                p.track(ids[1])->effects.push_back(e);
            }
            b.app.notifyChanged(true);
            b.start();
            Stereo out = b.listen(48000);
            {
                auto g = p.lock();
                change(p, ids[0]);
                ++p.structureVersion;
            }
            const Stereo loading = b.listen(48000);     // the engine does not know yet
            b.app.notifyChanged(true);
            const Stereo after = b.listen(48000);
            b.app.engine().stop();
            out.insert(out.end(), loading.begin(), loading.end());
            out.insert(out.end(), after.begin(), after.end());
            return out;
        };
        listenThrough([](Project&, int) {}, false);     // the faders are in place from now on
        for (const bool delayed : { false, true }) {
            const Stereo still = listenThrough([](Project&, int) {}, delayed);
            const auto same = [&](const Stereo& x) { float w = 0; for (size_t i = 0; i < x.size(); ++i) w = std::max(w, std::abs(x[i] - still[i])); return w < 1e-4f; };
            b.check(level(still, 48000, 96000) > 0.1f && same(listenThrough([](Project& p, int) {
                Track t;
                t.id = p.newId();
                t.kind = TrackKind::Instrument;
                t.type = InstrumentType::Synth;
                t.name = QStringLiteral("New");
                EffectSlot e;
                e.uid = p.newId();
                e.type = EffectType::Reverb;
                e.params = defaultValues(effectParams(e.type));
                t.effects.push_back(e);
                p.insertTrack(0, t);
            }, delayed)), delayed ? "adding a track does not stop the others, that wait for each other" : "adding a track does not stop the others");
            b.check(same(listenThrough([](Project& p, int first) { p.moveTrack(first, 0); }, delayed)), "nor does moving one");
        }
        const Stereo removed = listenThrough([](Project& p, int first) { p.removeTrack(first); }, false);
        b.check(level(removed, 48100, 96000) > 0.1f && biggestStep(removed, 100) < 0.21f, "nor does removing one");
    }
    // Loops at another tempo are prepared on all the cores
    {
        Project& p = b.fresh();
        for (int i = 0; i < 12; ++i) {
            b.audioTrack(p, QStringLiteral("Loop %1").arg(i), b.sound(QStringLiteral("many%1.wav").arg(i), 4 * 96000, [i](int k) { return 0.2f * std::sin(float(k) * (0.01f + 0.003f * float(i))); }), 4);
            p.clips.back().tempoSync = true;
            p.clips.back().sourceBpm = 100;
        }
        QElapsedTimer clock;
        clock.start();
        std::vector<SamplePtr> alone;
        for (const Clip& c : p.clips) alone.push_back(SampleCache::instance().stretched(c.audioPath, 100.0 / 120, 0));
        const double one = double(clock.nsecsElapsed()) * 1e-6;
        SampleCache::instance().clear();
        clock.restart();
        std::vector<SampleCache::Request> wanted;
        for (const Clip& c : p.clips) for (int twice = 0; twice < 2; ++twice) wanted.push_back({ c.audioPath, 100.0 / 120, 0 });
        wanted.push_back({ QStringLiteral("/nowhere.wav"), 2, 0 });
        SampleCache::instance().prepare(wanted);
        const double together = double(clock.nsecsElapsed()) * 1e-6;
        bool same = true;
        for (size_t i = 0; i < alone.size(); ++i) same &= SampleCache::instance().stretched(p.clips[i].audioPath, 100.0 / 120, 0)->left == alone[i]->left;
        fprintf(stderr, "     12 loops: %.0f ms one by one, %.0f ms together\n", one, together);
        b.check(same, "loops prepared together are the same");
        b.check(!SampleCache::instance().shown(QStringLiteral("/nowhere.wav")), "a sound that is missing is not drawn");
    }
    // A big song: 80 tracks, 2400 patterns, 150 000 notes
    {
        Project& p = b.fresh();
        p.loopEnd = 64 * TICKS_PER_BAR;
        const QString hit = b.sound(QStringLiteral("big.wav"), 4800, [](int i) { return 0.2f * std::sin(float(i) * 0.05f); });
        {
            auto g = p.lock();
            for (int i = 0; i < 80; ++i) {
                const int id = p.addTrack(TrackKind::Instrument, InstrumentType::Sampler, QStringLiteral("T%1").arg(i)).id;
                p.track(id)->samplePath = hit;
                for (int k = 0; k < 2; ++k) { EffectSlot e; e.uid = p.newId(); e.type = k ? EffectType::EQ : EffectType::Compressor; e.params = defaultValues(effectParams(e.type)); p.track(id)->effects.push_back(e); }
                for (int c = 0; c < 30; ++c) { auto& notes = p.pattern(p.addNoteClip(id, c * 4 * TICKS_PER_BAR, 4 * TICKS_PER_BAR).patternId)->notes; for (int k = 0; k < 64; ++k) { Note n; n.start = k * 24; n.key = 40 + k % 30; notes.push_back(n); } }
            }
        }
        // How long the sound would wait for each action, at worst: another thread asks for the project all the time
        const auto wait = [&](const char* what, const std::function<void()>& act) {
            std::atomic<bool> done { false };
            std::atomic<long long> worst { 0 };
            std::thread sound([&] {
                while (!done) {
                    const auto from = std::chrono::steady_clock::now();
                    { auto g = p.lockForSound(); }
                    worst = std::max<long long>(worst, std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - from).count());
                    std::this_thread::sleep_for(std::chrono::microseconds(50));
                }
            });
            const auto from = std::chrono::steady_clock::now();
            act();
            const double all = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
            done = true;
            sound.join();
            fprintf(stderr, "     big song, %s: %.1f ms, the sound waits %.1f ms\n", what, all, double(worst) / 1000);
            return double(worst) / 1000;
        };
        b.app.notifyChanged(true);
        wait("first edit", [&] { b.app.commit(QStringLiteral("big")); });
        const QByteArray whole = QJsonDocument(p.toJson()).toJson();
        double worst = 1e9;
        for (int i = 0; i < 4; ++i) {       // (the best of a few: the computer may be busy with something else)
            p.patterns[size_t(i)].notes[0].key += 1;
            p.tracks[size_t(i)].pan = 0.5f;
            double w = wait("edit", [&] { b.app.commit(QStringLiteral("big")); });
            w = std::max(w, wait("undo", [&] { b.app.undo(); }));
            b.check(QJsonDocument(p.toJson()).toJson() == whole, "undo gives the same project back");
            worst = std::min(worst, w);
        }
        b.check(worst < 30, "the sound does not wait for the history of a big song");
        // The copy aside is written in the background, as the song was when it began
        {
            const QString aside = ProjectStore::untitledAutosavePath();
            QFile::remove(aside);
            double window = 1e9;
            QElapsedTimer clock;
            for (int i = 0; i < 3; ++i) {
                clock.start();
                b.app.autosave();
                window = std::min(window, double(clock.nsecsElapsed()) * 1e-6);
                p.patterns[0].notes[0].key += 1;
                b.app.waitForAutosave();
                p.patterns[0].notes[0].key -= 1;
            }
            fprintf(stderr, "     big song, autosave: the window waits %.1f ms, all of it takes %.0f ms\n", window, double(clock.nsecsElapsed()) * 1e-6);
            Project back;
            b.check(back.load(aside) && QJsonDocument(back.toJson()).toJson() == QJsonDocument(p.toJson()).toJson(), "an autosave is the song as it was when it began");
            b.check(window < 60, "the window does not wait for an autosave");
            QFile::remove(aside);
        }
        // Saved and opened again
        {
            const QString path = b.dir.filePath(QStringLiteral("Big/Big.hstudio"));
            QDir().mkpath(QFileInfo(path).absolutePath());
            QString error;
            const QByteArray before = QJsonDocument(p.toJson()["patterns"].toArray()).toJson();
            wait("save", [&] { b.app.saveProject(path, &error); });
            wait("open", [&] { b.app.openProject(path, &error); });
            b.check(error.isEmpty() && QJsonDocument(p.toJson()["patterns"].toArray()).toJson() == before, "a big song is saved and opened");
        }
        // Drawing it, all in the window
        const auto draw = [&](const char* what, CanvasItem& view) {
            QImage picture(1600, 900, QImage::Format_ARGB32_Premultiplied);
            view.setSize(QSizeF(1600, 900));
            double least = 1e9;
            for (int i = 0; i < 4; ++i) least = std::min(least, wait(what, [&] { QPainter painter(&picture); view.paint(&painter); }));
            b.check(least < 10, "nor for its drawing");
        };
        { ArrangementView v; draw("arrangement", v); v.pxPerTick = 1600.0 / (120 * TICKS_PER_BAR); draw("arrangement, whole song", v); }
        { SequencerView v; draw("sequencer", v); }
        { PianoRollView v; b.app.openPianoRoll(p.clips[3].id, 0); draw("piano roll", v); }
        // Many clips removed at once
        std::set<int> many;
        for (size_t i = 0; i < 600; ++i) many.insert(p.clips[i * 3].id);
        wait("remove 600 clips", [&] { auto g = p.lock(); clips::remove(p, many); });
        b.check(p.clips.size() == p.patterns.size(), "their patterns go with them");
        b.app.commit(QStringLiteral("remove"));
        b.app.undo();
        wait("save", [&] { QString error; p.save(b.dir.filePath(QStringLiteral("big.hstudio")), &error); });
    }
    // The cores of the processor share the tracks, and nothing changes in what is heard
    {
        Project& p = b.fresh();
        p.loopEnd = 4 * TICKS_PER_BAR;
        const auto effect = [&](Track& t, EffectType type) -> EffectSlot& {
            EffectSlot e;
            e.uid = p.newId();
            e.type = type;
            e.params = defaultValues(effectParams(type));
            t.effects.push_back(e);
            return t.effects.back();
        };
        const int bus = p.addTrack(TrackKind::Bus, InstrumentType::Synth, QStringLiteral("Group")).id;
        std::vector<int> ids;
        for (int i = 0; i < 10; ++i) {
            const int id = p.addTrack(TrackKind::Instrument, InstrumentType::Synth, QStringLiteral("Synth %1").arg(i)).id;
            ids.push_back(id);
            Track& t = *p.track(id);
            t.volume = 0.4f;
            t.pan = float(i) / 5 - 1;
            if (i % 2) t.output = bus;
            effect(t, EffectType::EQ);
            effect(t, EffectType::Reverb);
            auto& notes = p.pattern(p.addNoteClip(id, 0, 4 * TICKS_PER_BAR).patternId)->notes;
            for (int k = 0; k < 24; ++k) { Note n; n.start = k * 48 + i; n.length = 60; n.key = 40 + (k * 7 + i * 5) % 40; notes.push_back(n); }
        }
        // Sidechains between tracks of the same rank, forwards, backwards and in a chain
        const size_t side = size_t(sidechainParam(EffectType::Compressor));
        for (const auto& [reader, read] : std::vector<std::pair<int, int>> { { 1, 0 }, { 2, 1 }, { 3, 7 }, { 7, 8 }, { 5, 5 }, { 9, 2 } }) {
            EffectSlot& e = effect(*p.track(ids[size_t(reader)]), EffectType::Compressor);
            e.params[0] = -40;
            e.params[side] = float(p.trackIndex(ids[size_t(read)]) + 1);
        }
        effect(*p.track(bus), EffectType::Compressor).params[side] = float(p.trackIndex(ids[0]) + 1);
        b.app.notifyChanged(true);
        const auto render = [&](int cores, double* seconds) {
            b.app.engine().setCores(cores, true);
            b.app.engine().prepareOffline(44100);       // everything is loaded again
            b.app.engine().prepareOffline(RATE);
            const auto from = std::chrono::steady_clock::now();
            Stereo out = b.play(4 * 96000);
            *seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - from).count();
            return out;
        };
        double alone, shared, many;
        render(1, &alone);      // faders are in place from now on
        const Stereo one = render(1, &alone), two = render(2, &shared), eight = render(8, &many);
        b.check(level(one, 0, 96000) > 0.01f && one == two && one == eight, "the same sound with one core and with several, to the last bit");
        fprintf(stderr, "     8 seconds of 10 tracks: %.0f ms with one core, %.0f with two, %.0f with eight\n", alone * 1000, shared * 1000, many * 1000);
        b.app.engine().setCores(1);
        Workers w;
        std::atomic<int> sum { 0 };
        bool exact = true;
        for (int threads : { 3, 0, 5 }) {
            w.resize(threads);
            for (int round = 0; round < 20000; ++round) {
                const int count = round % 37;
                sum = 0;
                w.run(count, [&](int i) { sum += i + 1; });
                exact &= sum == count * (count + 1) / 2;
            }
        }
        b.check(exact, "each part of the work is done once");
    }
    // A track or a clip turned into a recording sounds the same, at the same place
    {
        Project& p = b.fresh();
        p.loopEnd = 4 * TICKS_PER_BAR;
        const QString hit = b.sound(QStringLiteral("hit2.wav"), 9000, [](int i) { return 0.5f * std::cos(float(i) * 0.05f) * std::exp(-float(i) / 2500.f); });
        const int drum = p.addTrack(TrackKind::Instrument, InstrumentType::Sampler, QStringLiteral("Drum")).id;
        p.track(drum)->samplePath = hit;
        p.track(drum)->pan = 0.3f;
        const int clip = p.addNoteClip(drum, TICKS_PER_BAR, TICKS_PER_BAR).id;
        const int other = p.addNoteClip(drum, 2 * TICKS_PER_BAR, TICKS_PER_BAR).id;
        for (int i = 0; i < 4; ++i) for (const int c : { clip, other }) { Note n; n.start = i * 96; n.key = 60 + i; p.pattern(p.clip(c)->patternId)->notes.push_back(n); }
        const int synth = p.addTrack(TrackKind::Instrument, InstrumentType::Synth, QStringLiteral("Pumped")).id;
        EffectSlot e;
        e.uid = p.newId();
        e.type = EffectType::Compressor;
        e.params = defaultValues(effectParams(e.type));
        const size_t side = size_t(sidechainParam(e.type));
        e.params[side] = float(p.trackIndex(drum) + 1);
        p.track(synth)->effects.push_back(e);
        b.app.notifyChanged(true);
        b.app.commit(QStringLiteral("test"));
        const auto worst = [](const Stereo& x, const Stereo& y) { float w = 0; for (size_t i = 0; i < x.size(); ++i) w = std::max(w, std::abs(x[i] - y[i])); return w; };
        const Stereo live = b.play(3 * 96000);
        QString err;
        int made = bounce::track(drum, nullptr, &err);
        b.check(made && p.track(drum)->muted && p.clip(made)->start == TICKS_PER_BAR && p.track(p.clip(made)->track)->kind == TrackKind::Audio, "bounce a track: from the bar of its first sound, the original muted");
        b.check(int(p.track(synth)->effects[0].params[side]) == p.trackIndex(p.clip(made)->track) + 1, "what listened to it listens to the recording");
        b.check(level(live, 96000, 192000) > 0.1f && worst(live, b.play(3 * 96000)) < 1e-3f, "it sounds the same, attacks included");
        b.app.undo();
        b.check(!p.track(drum)->muted && !p.clip(made), "undo takes it away");
        made = bounce::clip(clip, nullptr, &err);
        const int second = bounce::clip(other, nullptr, &err);
        b.check(made && second && p.clip(clip)->muted && p.clip(made)->start == TICKS_PER_BAR && p.clip(second)->start == 2 * TICKS_PER_BAR, "bounce clips");
        b.check(p.clip(made)->track != drum && !p.track(drum)->muted, "on another track");
        b.check(worst(live, b.play(3 * 96000)) < 2e-3f, "they sound the same, without the clips around them");
        // Over a change of tempo
        b.app.undo();
        b.app.undo();
        p.addTempo({ 2 * TICKS_PER_BAR + 96, 87, false });
        b.app.notifyChanged(true);
        b.app.commit(QStringLiteral("tempo"));
        const Stereo slower = b.play(4 * 96000);
        b.check(bounce::track(drum, nullptr, &err) && worst(slower, b.play(4 * 96000)) < 1e-3f, "a bounced track keeps its place over a change of tempo");
        b.app.undo();
        b.check(freeze::track(drum, nullptr, &err) && worst(slower, b.play(4 * 96000)) < 1e-3f, "a frozen one too");
        const size_t clips = p.clips.size();
        const int empty = p.addNoteClip(synth, 0, TICKS_PER_BAR).id;
        b.check(!bounce::clip(empty, nullptr, &err) && !err.isEmpty() && p.clips.size() == clips + 1, "nothing is made from silence");
    }
    // Recordings cut and joined
    {
        Project& p = b.fresh();
        p.loopEnd = 4 * TICKS_PER_BAR;
        // Four words of half a second in the noise of a room, one second apart
        unsigned seed = 1;
        const QString words = b.sound(QStringLiteral("words.wav"), 4 * RATE + 20000, [&](int i) {
            seed = seed * 1664525u + 1013904223u;
            const float room = (float(seed >> 16) / 65536.f - 0.5f) * 0.004f;
            const int in = i % RATE;
            return room + (in > 12000 && in < 36000 && i < 4 * RATE ? 0.4f * std::sin(float(i) * 0.03f) * std::min(1.f, float(36000 - in) / 4000.f) : 0.f);
        });
        const int voice = b.audioTrack(p, QStringLiteral("Voice"), words, 3);
        const int whole = p.clips.back().id;
        b.app.notifyChanged(true);
        b.app.commit(QStringLiteral("test"));
        const auto worst = [](const Stereo& x, const Stereo& y) { float w = 0; for (size_t i = 0; i < std::min(x.size(), y.size()); ++i) w = std::max(w, std::abs(x[i] - y[i])); return w; };
        const Stereo uncut = b.play(5 * RATE);
        for (const double bpm : { 120.0, 97.3 }) {
            p.bpm = bpm;
            b.app.notifyChanged(true);
            const Stereo before = b.play(5 * RATE);
            clips::Ids pieces { whole };
            for (const int at : { 60, 61, 100, 133, 250 }) for (const int id : clips::Ids(pieces)) if (const int right = clips::split(p, id, at)) pieces.insert(right);
            b.app.notifyChanged(true);
            b.check(pieces.size() == 6 && worst(before, b.play(5 * RATE)) == 0, "a recording cut in pieces sounds as before, to the last bit");
            b.app.engine().prepareOffline(RATE);
            p.clips.erase(p.clips.begin() + 1, p.clips.end());
            p.clips[0].length = 3 * TICKS_PER_BAR;
        }
        p.bpm = 120;
        b.app.notifyChanged(true);
        // One clip per word
        b.app.selectClip(whole);
        ClipController::removeSilences();
        std::vector<Clip> now = p.clips;
        std::sort(now.begin(), now.end(), [](const Clip& x, const Clip& y) { return x.start < y.start; });
        bool placed = now.size() == 4;
        for (size_t i = 0; placed && i < now.size(); ++i) {
            const double from = now[i].start * 250.0 - (double(i) * RATE + 12000), to = (now[i].start + now[i].length) * 250.0 - (double(i) * RATE + 36000);
            placed = from < 0 && from > -4000 && to > -2500 && to < 12000 && now[i].start == now[i].offset;
        }
        b.check(placed && b.app.selectedClips().size() == 4, "a clip per word, a little before and after it, at their place");
        const Stereo clean = b.play(5 * RATE);
        b.check(level(clean, 0, 9000) == 0 && level(clean, 45000, 57000) == 0 && worst(Stereo(clean.begin() + 12000, clean.begin() + 34000), Stereo(uncut.begin() + 12000, uncut.begin() + 34000)) < 1e-6f, "the room is gone between them, the words are untouched");
        // Joined again: one recording, that sounds the same
        ClipController::join();
        b.check(p.clips.size() == 1 && p.clips[0].start == now[0].start && p.clips[0].track == voice && worst(clean, b.play(5 * RATE)) < 1e-3f, "clips joined into one sound the same");
        b.app.undo();
        b.check(p.clips.size() == 4, "undo gives them back");
        b.app.undo();
        b.check(p.clips.size() == 1 && p.clips[0].length == 3 * TICKS_PER_BAR && worst(uncut, b.play(5 * RATE)) < 1e-3f, "and the recording as it was");
        b.app.selectClip(whole);
        { auto g = p.lock(); Clip& c = p.clips[0]; c.offset = c.start = 60; c.length = 60; }
        ClipController::removeSilences();
        b.check(p.clips.size() == 1, "one word has no silence to lose");

        // Two sounds that follow each other melt: constant levels, with nothing to give or with some
        for (const int spare : { 0, 24 }) {
            p.clips.clear();
            p.patterns.clear();
            const QString flat = b.sound(QStringLiteral("flat%1.wav").arg(spare), 96000 + spare * 250, [](int) { return 0.4f; });
            const QString other = b.sound(QStringLiteral("other%1.wav").arg(spare), 200000, [](int) { return 0.4f; });
            for (int i = 0; i < 2; ++i) {
                Clip c;
                c.id = p.newId();
                c.type = ClipType::Audio;
                c.track = voice;
                c.start = i * TICKS_PER_BAR;
                c.length = TICKS_PER_BAR;
                c.offset = i * spare;
                c.audioPath = i ? other : flat;
                c.tempoSync = false;
                p.clips.push_back(c);
            }
            b.app.selectClips({ p.clips[0].id, p.clips[1].id });
            b.app.notifyChanged(true);
            b.app.commit(QStringLiteral("test"));
            const Stereo hole = b.play(3 * RATE);
            ClipController::crossfade();
            const Clip &x = p.clips[0], &y = p.clips[1];
            const int over = x.start + x.length - y.start;
            if (!spare) { b.check(over <= 0 && x.fadeOut == 0 && y.fadeIn == 0, "no crossfade without a sound to overlap"); continue; }
            const Stereo melted = b.play(3 * RATE);
            float low = 1, high = 0;
            for (int i = 94000; i < 98000; ++i) { low = std::min(low, melted[size_t(i)]); high = std::max(high, melted[size_t(i)]); }
            b.check(over == 6 && x.fadeOut == 6 && y.fadeIn == 6 && y.start - y.offset == TICKS_PER_BAR - spare, "what was cut away comes back for the crossfade, at the same place");
            b.check(level(hole, 95990, 96010) > 0 && low > 0.38f && high < 0.6f && biggestStep(Stereo(melted.begin() + 90000, melted.begin() + 100000), 0) < 0.002f, "no hole and no click at the joint");
            // Overlaps are taken as they are; a second time changes nothing
            { auto g = p.lock(); p.clips[1].start -= 90; }
            ClipController::crossfade();
            const int once = p.clips[0].fadeOut;
            ClipController::crossfade();
            b.check(once == 96 && p.clips[0].fadeOut == 96 && p.clips[1].fadeIn == 96, "an overlap is the length of its crossfade");
        }

        // The volume line of a recording
        {
            p.clips.clear();
            const QString flat = b.sound(QStringLiteral("line.wav"), 200000, [](int i) { return i < 100000 ? 0.2f : 0.1f; });
            Clip c;
            c.id = p.newId();
            c.type = ClipType::Audio;
            c.track = voice;
            c.length = TICKS_PER_BAR + 96;
            c.audioPath = flat;
            c.tempoSync = false;
            p.clips.push_back(c);
            const int id = c.id;
            b.app.notifyChanged(true);
            const Stereo plain = b.play(3 * RATE);
            b.app.selectClip(id);
            ClipController clip;
            clip.setVolumeLine(true);
            b.check(clip.volumeLine() && p.clips[0].points.size() == 2 && worst(plain, b.play(3 * RATE)) < 1e-6f, "a new volume line changes nothing");
            // Down 12 dB on the second beat, back on the third, silent at the end of the bar
            { auto g = p.lock(); p.clips[0].points = { { 0, 0.75f }, { 96, 0.75f }, { 97, 0.5f }, { 192, 0.5f }, { 193, 0.75f }, { 288, 0.75f }, { 384, 0.f } }; }
            b.app.notifyChanged(false);
            b.app.commit(QStringLiteral("test"));
            const Stereo shaped = b.play(3 * RATE);
            const float full = plain[30000];
            b.check(std::abs(shaped[12000] - full) < 1e-5f && std::abs(shaped[36000] / full - 0.2512f) < 1e-3f && std::abs(shaped[60000] - full) < 1e-5f && shaped[84000] < full * 0.2f && shaped[97000] == 0, "a part softer, another as it was, silence");
            b.check(biggestStep(Stereo(shaped.begin(), shaped.begin() + 94000), 300) < 0.002f, "without a click");
            const auto pieces = [&] { clips::split(p, id, 100); clips::split(p, id, 50); return p.clips.size() == 3; };
            b.check(pieces(), "cut in three");
            b.app.notifyChanged(true);
            b.check(worst(shaped, b.play(3 * RATE)) == 0, "cut in pieces, it is the same to the last bit");
            b.app.undo();
            b.app.redo();
            Project read;
            b.check(read.fromJson(p.toJson()) && read.clips[0].points.size() == 7 && read.toJson() == p.toJson(), "it is saved");
            Clip back = p.clips[0];
            back.points = { { 0, 0.2f, 0.5f }, { 96, 0.9f } };
            back.offset = 0;
            sampling::reverseClip(back, flat, 2.0, 120);
            b.check(back.points.size() == 2 && back.points[0].tick == 288 && back.points[0].value == 0.9f && back.points[1].tick == 384 && std::abs(automation::valueAt(back.points, 384 - 30) - automation::valueAt({ { 0, 0.2f, 0.5f }, { 96, 0.9f } }, 30)) < 1e-3f, "backwards with its sound");
        }

        // Note clips: their repeats, their transposition and their swing become notes
        p.clips.clear();
        const int keys = p.addTrack(TrackKind::Instrument, InstrumentType::Sampler, QStringLiteral("Keys")).id;
        p.track(keys)->samplePath = b.sound(QStringLiteral("key.wav"), 20000, [](int i) { return 0.3f * std::sin(float(i) * 0.03f) * std::exp(-float(i) / 4000.f); });
        Clip& loop = p.addNoteClip(keys, 0, TICKS_PER_BAR, 96);
        const int first = loop.id;
        p.pattern(loop.patternId)->notes = { { 0, 24, 60 }, { 24, 200, 64 } };
        p.pattern(loop.patternId)->swing = 8.f / (TICKS_PER_STEP * 0.66f);      // eight ticks
        const int copy = p.duplicateClip(first, TICKS_PER_BAR + 96, true).id;
        p.clip(copy)->transpose = 7;
        b.app.selectClips({ first, copy });
        b.app.notifyChanged(true);
        b.app.commit(QStringLiteral("test"));
        const Stereo two = b.play(6 * RATE);
        ClipController::join();
        const Pattern* one = p.clips.size() == 1 ? p.pattern(p.clips[0].patternId) : nullptr;
        b.check(one && one->length == 2 * TICKS_PER_BAR + 96 && one->notes.size() == 16 && one->notes[1].start == 32 && one->notes[8].start == TICKS_PER_BAR + 96 && one->notes[8].key == 67 && p.patterns.size() == 1, "note clips joined into one");
        b.check(level(two, 0, RATE) > 0.01f && worst(two, b.play(6 * RATE)) < 1e-3f, "which sounds the same");
    }
    // Time signatures: bars, the loop, the metronome and grooves follow
    {
        Project& p = b.fresh();
        p.meter = { 3, 4 };
        p.loopEnd = 3 * PPQ;
        b.app.engine().setMetronome(true);
        const Stereo clicks = b.play(4 * 72000);
        b.app.engine().setMetronome(false);
        // a high click has more changes of sign than a low one: one in three
        std::string heard;
        for (int beat = 0; beat < 12; ++beat) {
            int crossings = 0;
            for (int i = beat * 24000 + 1; i < beat * 24000 + 960; ++i) crossings += (clicks[size_t(i)] > 0) != (clicks[size_t(i - 1)] > 0);
            heard += crossings > 52 ? 'X' : crossings > 20 ? 'x' : '.';
        }
        b.check(heard == "XxxXxxXxxXxx", "the metronome counts three beats");
    }
    // Files in floating point have room above 0 dB, and a file that cannot be written is said to be so
    {
        const QString loud = b.sound(QStringLiteral("loud.wav"), 4800, [](int i) { return 3.f * std::sin(float(i) * 0.05f); });
        const SamplePtr s = SampleCache::instance().get(loud);
        b.check(s && *std::max_element(s->left.begin(), s->left.end()) > 2.99f, "32-bit files keep the peaks above 0 dB");
        QString err;
        const std::vector<float> x(48000, 0.1f);
        b.check(!SampleCache::writeWav(b.dir.filePath(QStringLiteral("no/such/folder.wav")), x.data(), x.data(), 48000, RATE, 24, &err) && !err.isEmpty(), "a file that cannot be written is reported");
    }
    // The echoes of the Delay are at their place after the tempo changed
    {
        Project& p = b.fresh();
        p.looping = false;
        const QString one = b.sound(QStringLiteral("one.wav"), 48000 * 8, [](int i) { return i == 48000 * 4 ? 0.5f : 0.f; });
        const int id = b.audioTrack(p, QStringLiteral("One"), one, 4);
        EffectSlot e;
        e.uid = p.newId();
        e.type = EffectType::Delay;
        e.params = defaultValues(effectParams(e.type));
        p.track(id)->effects.push_back(e);
        b.app.notifyChanged(true);
        b.play(4800);
        p.bpm = 60;     // the plugin goes from the echo of one tempo to the echo of the other
        const auto at = peaks(b.play(48000 * 7), 0.01f);
        const float beats[] = { 1.f, 0.5f, 0.75f, 0.25f, 2.f / 3.f, 1.f / 3.f, 2.f };
        const int echo = 48000 * 4 + int(std::lround(48000 * beats[int(e.params[0])]));
        b.check(std::find(at.begin(), at.end(), 48000 * 4) != at.end() && std::any_of(at.begin(), at.end(), [&](int i) { return std::abs(i - echo) <= 1; }), "echoes are in time after a change of tempo");
    }
    // Loudness: the reference signals of EBU Tech 3341, and the true peak between two samples
    {
        const auto sine = [](double hz, double gain, double phase, int frames, int rate) {
            std::vector<float> x(size_t(frames), 0.f);
            for (int i = 0; i < frames; ++i) x[size_t(i)] = float(gain * std::sin(2 * M_PI * hz * i / rate + phase));
            return x;
        };
        for (const int rate : { 44100, 48000, 96000 }) {
            Loudness m;
            m.prepare(float(rate));
            const auto x = sine(1000, std::pow(10.0, -23 / 20.0), 0, rate * 20, rate);
            m.process(x.data(), x.data(), int(x.size()));
            const auto quiet = sine(1000, std::pow(10.0, -40 / 20.0), 0, rate * 20, rate);     // 17 LU under: left out
            m.process(quiet.data(), quiet.data(), int(quiet.size()));
            b.check(std::abs(m.integrated() + 23.f) < 0.1f && std::abs(m.shortTerm() + 40.f) < 0.1f, qPrintable(QStringLiteral("loudness of a reference tone at %1 Hz").arg(rate)));
        }
        Loudness m;
        m.prepare(48000);
        const auto x = sine(12000, 0.5, M_PI / 4, 48000, 48000);        // samples at 0.354, peaks at 0.5
        m.process(x.data(), x.data(), int(x.size()));
        b.check(std::abs(m.truePeak() + 6.02f) < 0.2f, "true peak between the samples");
    }
    // Exporting the loop section, seamless loops, target level
    {
        Project& p = b.fresh();
        const QString late = b.sound(QStringLiteral("late.wav"), 96000, [](int i) { return i >= 90000 && i < 94000 ? 0.4f * std::sin(float(i) * 0.1f) : 0.f; });
        const int one = b.audioTrack(p, QStringLiteral("One"), late);
        p.clips.back().start = 2 * TICKS_PER_BAR;
        p.loopStart = 2 * TICKS_PER_BAR;
        p.loopEnd = 3 * TICKS_PER_BAR;
        EffectSlot e;
        e.uid = p.newId();
        e.type = EffectType::Delay;
        e.params = defaultValues(effectParams(e.type));
        p.track(one)->effects.push_back(e);
        b.app.notifyChanged(true);
        const auto render = [&](AudioEngine::ExportOptions opt, AudioEngine::ExportReport* report = nullptr) {
            opt.wavPath = b.dir.filePath(QStringLiteral("part %1.wav").arg(p.newId()));
            opt.bits = 32;
            QString err;
            const bool ok = b.app.engine().exportSong(opt, nullptr, &err, report);
            const SamplePtr s = ok ? SampleCache::decodeFile(opt.wavPath, RATE) : nullptr;
            return s ? s->left : Stereo();
        };
        using Options = AudioEngine::ExportOptions;
        Options opt;
        opt.part = Options::Part::Section;
        const Stereo section = render(opt);
        b.check(section.size() == 96000 + 2 * RATE && level(section, 0, 89000) < 1e-3f && level(section, 90000, 94000) > 0.2f && level(section, 96000, 150000) > 0.01f, "only the loop section is exported, with its tail");
        opt.part = Options::Part::SeamlessSection;
        const Stereo loop = render(opt);
        bool ok = loop.size() == 96000;
        for (size_t i = 0; ok && i < 60000; ++i) ok = std::abs(loop[i] - section[i] - section[i + 96000]) < 0.02f;
        b.check(ok && level(loop, 0, 60000) > 0.01f, "a seamless loop starts with the tail of its end");

        opt = {};
        opt.level = Options::Level::Loudness;
        opt.lufs = -30.f;
        AudioEngine::ExportReport report;
        render(opt, &report);
        b.check(std::abs(report.lufs + 30.f) < 0.05f && !report.heldByPeaks, "the file has the loudness that was asked");
        opt.lufs = -5.f;
        const Stereo loud = render(opt, &report);
        Loudness check;
        check.prepare(RATE);
        check.process(loud.data(), loud.data(), int(loud.size()));
        b.check(report.heldByPeaks && std::abs(report.truePeak + 1.f) < 0.05f && std::abs(check.truePeak() + 1.f) < 0.05f, "and never goes over -1 dB");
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
    // Staccato: half of the note is heard; an accent is louder
    {
        const auto heard = [&](int marks) {
            Project& p = b.fresh();
            const int id = p.addTrack(TrackKind::Instrument, InstrumentType::Sampler, QStringLiteral("Hold")).id;
            Track& t = *p.track(id);
            t.params = defaultValues(instrumentParams(InstrumentType::Sampler));
            t.params[SamplerP::OneShot] = 0;    // as long as the note
            t.samplePath = flat;
            Note n;
            n.length = TICKS_PER_BAR / 2;       // a second
            n.velocity = 0.5f;
            n.marks = marks;
            p.pattern(p.addNoteClip(id, 0, TICKS_PER_BAR, TICKS_PER_BAR).patternId)->notes = { n };
            const Stereo x = b.play(48000);
            return std::array { level(x, 12000, 20000), level(x, 40000, 46000) };
        };
        const auto plain = heard(0), shorter = heard(Note::Staccato), louder = heard(Note::Accent);
        b.check(plain[1] > 0.01f && std::abs(shorter[0] - plain[0]) < 1e-4f && shorter[1] < plain[1] * 0.02f && louder[0] > plain[0] * 1.1f && louder[1] > 0.01f, "staccato is short, an accent is louder");
    }
    // The sound given to an effect: heard, changed while the effect is there, and taken away
    {
        const auto echo = [](int late) { return [late](int i) { return i == 0 ? 0.5f : i == late ? 0.45f : 0.f; }; };
        const QString near = b.sound(QStringLiteral("near.wav"), 9000, echo(3000)), far = b.sound(QStringLiteral("far.wav"), 9000, echo(7000));
        Project& p = b.fresh();
        const int track = b.audioTrack(p, QStringLiteral("Tick"), tick);
        EffectSlot e;
        e.uid = p.newId();
        e.type = effectForFeature(QStringLiteral("effect:Rooms"));
        const auto& infos = effectParams(e.type);
        e.params = defaultValues(infos);
        for (size_t i = 0; i < infos.size(); ++i) {
            if (infos[i].name == QStringLiteral("Place")) e.params[i] = float(infos[i].choices.indexOf(QStringLiteral("Your own")));
            if (infos[i].name == QStringLiteral("Mix")) e.params[i] = 1;
        }
        const auto heard = [&](const QString& file) {
            p.track(track)->effects.front().file = file;
            // Live, it is made ready by another thread: this test goes faster than time
            b.play(4800);
            QThread::msleep(200);
            b.play(9600);
            const Stereo x = b.play(24000);
            const auto at = [&](int i) { return level(x, size_t(i - 60), size_t(i + 60)) > 0.04f; };
            return std::array { at(1000), at(4000), at(8000) };
        };
        if (!infos.empty()) {
            { auto g = p.lock(); p.track(track)->effects.push_back(e); }
            b.check(heard(near) == std::array { true, true, false }, "an effect plays the sound it was given");
            b.check(heard(far) == std::array { true, false, true }, "another one, while the effect is there");
            b.check(heard({}) == std::array { true, false, false }, "and none");
        }
    }
    // What the Meters look at: every sample once, both sides, with its place in the song
    {
        Project& p = b.fresh();
        const QString click = b.sound(QStringLiteral("scope.wav"), 96000, [](int i) { return i == 24000 ? 0.5f : 0.f; });
        const int track = b.audioTrack(p, QStringLiteral("Click"), click);
        p.track(track)->pan = -1;
        Scope& scope = b.app.engine().watched(0);
        scope.watch(track);
        const unsigned from = scope.head();
        b.play(24480);
        const auto hit = scope.at(from + 24000), before = scope.at(from + 23999);
        b.check(scope.head() - from == 24480 && hit.left > 0.3f && hit.right < 0.01f && before.left == 0 && std::abs(hit.tick - 96) < 0.02f, "meters read every sample, on its side and at its place in the song");
        WaveMeter::Wave wave {};
        int last = -1;
        double free = 0;
        std::vector<Scope::Point> points;
        for (int turn = 0; turn < 3; ++turn) for (int i = 0; i < 24000; ++i) points.push_back({ i == 6000 ? 1.f : 0.f, i == 6000 ? 1.f : 0.f, float(turn * 96 + i * 0.004) });
        WaveMeter::add(wave, last, free, points, 96, 0.004);
        int high = 0;
        for (const auto& c : wave) high += c.high > 0.5f;
        b.check(high == 1 && wave[size_t(WaveMeter::COLUMNS / 4)].high == 1, "the wave of each beat is drawn at the same place");
        scope.watch(Scope::NOBODY);
    }
    // Several mixes of a song: each keeps its volumes, sends and effects, and nothing is lost on the way
    {
        Project& p = b.fresh();
        const QString tone = b.sound(QStringLiteral("mixes.wav"), 96000, [](int i) { return 0.25f * std::sin(float(i) * 0.05f); });
        const int voice = b.audioTrack(p, QStringLiteral("Voice"), tone), other = b.audioTrack(p, QStringLiteral("Other"), tone), room = b.bus(p, QStringLiteral("Room"));
        p.track(other)->muted = true;
        const auto slot = [&](EffectType type) { EffectSlot e; e.uid = p.newId(); e.type = type; e.params = defaultValues(effectParams(type)); return e; };
        // One of ours, loaded as if it came from elsewhere: its settings are its own
        EffectSlot foreign = slot(EffectType::Vst3);
        foreign.pluginPath = PluginManager::instance().nativeBundle(QStringLiteral("effect:Utility"));
        foreign.pluginName = QStringLiteral("Utility");
        EffectSlot follower = slot(EffectType::Compressor);
        const size_t side = size_t(sidechainParam(EffectType::Compressor));
        follower.params[side] = float(p.trackNumber(other));
        p.track(voice)->effects = { foreign };
        p.track(room)->effects = { follower };
        MixesController mixes;
        b.app.notifyChanged(true);
        b.app.commit(QStringLiteral("test"));
        const auto loud = [&] { return level(b.play(96000), 48000, 96000); };
        const auto turn = [&](double gain) {
            auto* plugin = b.app.engine().effectPlugin(foreign.uid);
            if (!plugin) return;
            for (const PluginParam& x : plugin->parameters()) if (x.name == QStringLiteral("Gain")) plugin->editLikeWindow(x.id, gain < 0 ? x.info().toNorm(x.value) : gain);
        };
        const float first = loud();
        b.check(mixes.list().isEmpty(), "a song has a single mix");
        mixes.add();
        b.check(mixes.list().size() == 2 && mixes.current() == mixes.list()[1].toMap()["id"].toInt() && std::abs(loud() - first) < 1e-3f, "another mix begins as a copy");
        const int one = mixes.list()[0].toMap()["id"].toInt(), two = mixes.current();
        const EffectSlot added = slot(EffectType::Chorus);
        {
            auto g = p.lock();
            Track& t = *p.track(voice);
            t.volume *= 0.5f;       // four times softer: the fader is quadratic
            t.sends = { { room, 0.7f } };
            t.effects.push_back(added);
            modulation::addLfo(p, QStringLiteral("fx/%1/%2/0").arg(voice).arg(added.uid));
            ++p.structureVersion;
        }
        b.app.notifyChanged(true);
        b.app.commit(QStringLiteral("test"));
        turn(0.0);
        const float quiet = loud();
        b.check(quiet < first * 0.2f, "it changes by itself");
        mixes.go(one);
        const auto now = [&]() -> const Track& { return *p.track(voice); };     // an undo gives other tracks
        b.check(std::abs(loud() - first) < 1e-3f && now().sends.empty(), "the first one is as it was, plugins too");
        b.check(now().effects.size() == 2 && now().effects[1].uid == added.uid && now().effects[1].bypass && p.lfos.size() == 1, "an effect it did not have is off, and keeps what moves it");
        mixes.go(two);
        b.check(std::abs(loud() - quiet) < 1e-3f && now().sends.size() == 1 && !now().effects[1].bypass, "and back");
        b.app.undo();
        b.check(p.mix == one && std::abs(loud() - first) < 1e-3f, "undo goes back too, with the settings of the plugins");
        b.app.redo();
        b.check(p.mix == two && std::abs(loud() - quiet) < 1e-3f, "and redo");
        // While the song plays, automation moves the fader: the mix keeps its resting value
        {
            auto g = p.lock();
            Clip c;
            c.id = p.newId();
            c.type = ClipType::Automation;
            c.track = voice;
            c.start = 0;
            c.length = TICKS_PER_BAR;
            c.paramId = QStringLiteral("tr/%1/vol").arg(voice);
            c.points = { { 0, 0.1f }, { TICKS_PER_BAR, 0.1f } };
            p.clips.push_back(c);
        }
        const float rest = now().volume;
        b.start();
        b.listen(24000);
        mixes.next();
        b.listen(24000);
        mixes.next();
        b.listen(24000);
        b.app.engine().stop();
        b.check(p.mix == two && std::abs(now().volume - rest) < 1e-5f, "changed while the song plays, a mix keeps its faders and not what moves them");
        { auto g = p.lock(); std::erase_if(p.clips, [](const Clip& c) { return c.type == ClipType::Automation; }); }
        // Tracks that move, come and go
        {
            auto g = p.lock();
            p.moveTrack(other, voice);
        }
        b.app.notifyChanged(true);
        mixes.go(one);
        b.check(int(p.track(room)->effects[0].params[side]) == p.trackNumber(other), "a sidechain follows its track in every mix");
        const int late = b.audioTrack(p, QStringLiteral("Late"), tone);
        p.track(late)->volume = 0.3f;
        mixes.go(two);
        b.check(std::abs(p.track(late)->volume - 0.3f) < 1e-5f, "a track that a mix does not know stays as it is");
        Project read;
        b.check(read.fromJson(p.toJson()) && read.mixes.size() == 2 && read.mix == two && read.toJson() == p.toJson() && read.nextId > added.uid, "mixes are saved");
        { auto g = p.lock(); p.removeTrack(room); }
        b.app.notifyChanged(true);
        mixes.go(one);
        mixes.go(two);
        b.check(p.track(voice)->sends.empty(), "a bus that is gone is gone from every mix");
        const float volume = p.track(voice)->volume;
        mixes.remove(one);
        b.check(mixes.list().isEmpty() && p.mix == 0 && p.track(voice)->volume == volume, "with a single one left, there is nothing to compare");
        mixes.add();
        mixes.remove(mixes.current());
        b.check(mixes.list().isEmpty() && p.track(voice)->volume == volume, "the one being worked on can be deleted");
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
    b.failures += runTuningSelfTest();
    fprintf(stderr, b.failures ? "SELFTEST FAILED\n" : "SELFTEST OK\n");
    b.app.engine().shutdown();
    return b.failures;
}

} // namespace halfstar
