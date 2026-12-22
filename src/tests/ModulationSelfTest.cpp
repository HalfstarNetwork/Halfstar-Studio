// Macros, LFOs and MIDI controllers: what they do to the settings, and to the sound
#include "ModulationSelfTest.h"
#include "ClockFollower.h"
#include "MachinePlayer.h"
#include "audio/SampleAnalysis.h"
#include "core/App.h"
#include "core/Automation.h"
#include "core/Gestures.h"
#include "core/MidiLinks.h"
#include "core/Live.h"
#include "core/Modulation.h"
#include "core/PluginManager.h"
#include "quick/PluginSettings.h"
#include "ui/TrackActions.h"

#include <QTemporaryDir>
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace halfstar {

using namespace modulation;

int runModulationSelfTest() {
    int failures = 0;
    auto check = [&](bool ok, const char* what) { fprintf(stderr, "%s %s\n", ok ? "PASS" : "FAIL", what); failures += !ok; };
    auto close = [](float a, float b) { return std::abs(a - b) < 1e-3f; };
    auto& a = App::get();
    Project& p = a.project();
    a.engine().prepareOffline(48000);

    // Shapes
    {
        bool ok = true;
        Lfo l;
        l.id = 7;
        l.values = defaultValues(lfoParams());
        l.values[LfoP::Rate] = 5;       // a quarter note
        for (int shape = 0; shape < int(LfoShape::Count); ++shape) {
            l.values[LfoP::Shape] = float(shape);
            for (int t = 0; t < 4000; ++t) ok &= std::abs(lfoValue(l, t * 0.7)) <= 1.f && lfoValue(l, t * 0.7) == lfoValue(l, t * 0.7);
        }
        check(ok, "LFO shapes stay in their range, and are the same each time");
        l.values[LfoP::Shape] = 0;
        check(close(lfoValue(l, 0), 0) && close(lfoValue(l, 24), 1) && close(lfoValue(l, 72), -1), "a sine lasts a cycle");
        l.values[LfoP::Phase] = 0.25f;
        check(close(lfoValue(l, 0), 1), "the phase moves its start");
        l.values[LfoP::Shape] = float(LfoShape::Random);
        l.values[LfoP::Phase] = 0;
        check(lfoValue(l, 10) == lfoValue(l, 90) && lfoValue(l, 10) != lfoValue(l, 100), "random steps change at each cycle");
        check(lfoParams()[LfoP::Shape].choices.size() == int(LfoShape::Count), "every shape has a name");
    }

    // Shapes drawn by hand
    {
        Lfo l;
        l.id = 7;
        l.values = defaultValues(lfoParams());
        bool ok = true;
        for (const LfoShape shape : { LfoShape::Sine, LfoShape::Triangle, LfoShape::RampUp, LfoShape::RampDown, LfoShape::Square }) {
            Lfo same = l;
            l.values[LfoP::Shape] = float(shape);
            same.values[LfoP::Shape] = float(LfoShape::Drawn);
            same.points = pointsOf(shape);
            for (int t = 0; t < 768; t += 5) ok &= std::abs(lfoValue(l, t) - lfoValue(same, t)) < 0.06f;
        }
        check(ok, "a drawing that starts from a shape is the same shape");
        l.values[LfoP::Shape] = float(LfoShape::Drawn);
        for (const auto& s : drawnShapes()) {
            auto points = s.points;
            tidyPoints(points);
            ok &= points.size() == s.points.size() && points.front().tick == 0 && points.back().tick == Lfo::SPAN;
        }
        check(ok && drawnShapes().size() > 5, "the ready-made movements are whole");
        l.points = drawnShapes().front().points;        // pump
        l.values[LfoP::Depth] = 0.8f;
        l.values[LfoP::Way] = float(LfoWay::Down);
        check(close(lfoOffset(l, 0), -0.8f) && close(lfoOffset(l, 380), 0.f), "down only: from the value of the knob, never above");
        l.values[LfoP::Way] = float(LfoWay::Up);
        check(close(lfoOffset(l, 0), 0.f) && close(lfoOffset(l, 380), 0.8f), "up only");
        std::vector<AutoPoint> wild { { 2000, 3.f }, { -5, -1.f }, { 100, 0.5f } };
        tidyPoints(wild);
        check(wild.size() == 3 && wild[0].tick == 0 && wild[1].tick == 100 && wild[2].tick == Lfo::SPAN && wild[2].value == 1.f, "points are put back in order");
    }

    // One audio track with a constant sound: its level is the setting that moves
    QTemporaryDir dir;
    const QString flat = dir.filePath(QStringLiteral("flat.wav"));
    {
        const std::vector<float> x(96000 * 2, 0.25f);
        SampleCache::writeWav(flat, x.data(), x.data(), int(x.size()), 48000, 32);
    }
    int track = 0;
    const auto fresh = [&] {
        a.newProject(QStringLiteral("halfstar.basic"));
        {
            auto g = p.lock();
            p.clear();
            p.master.effects.clear();
            track = p.addTrack(TrackKind::Audio, InstrumentType::Sampler, QStringLiteral("Flat")).id;
            p.track(track)->volume = 0.5f;
            Clip c;
            c.id = p.newId();
            c.type = ClipType::Audio;
            c.track = track;
            c.audioPath = flat;
            c.tempoSync = false;
            p.clips.push_back(c);
        }
        a.notifyChanged(true);
        a.commit(QStringLiteral("test"));
    };
    const auto listen = [&](int blocks) {
        std::vector<float> buf(2 * 480), out;
        for (int i = 0; i < blocks; ++i) {
            a.engine().audioCallback(buf.data(), 480);
            for (int k = 0; k < 480; ++k) out.push_back(buf[size_t(k) * 2]);
        }
        return out;
    };
    const auto start = [&] { a.engine().setPosition(0); a.engine().play(); };
    const QString volume = QStringLiteral("tr/%1/vol"), pan = QStringLiteral("tr/%1/pan");

    // An LFO on a fader
    {
        fresh();
        int id;
        {
            auto g = p.lock();
            id = addLfo(p, volume.arg(track));
            Lfo& l = p.lfos.front();
            l.values[LfoP::Shape] = float(LfoShape::Square);
            l.values[LfoP::Rate] = 5;   // half a second at 120 BPM
            l.values[LfoP::Depth] = 0.6f;
        }
        start();
        const auto x = listen(50);
        const float up = x[10000], down = x[22000];
        check(up > 0 && close(up / down, 16.f), "an LFO moves the fader both ways, in time");     // 0.8 and 0.2, squared
        Project saved;
        { auto g = p.lock(); saved.fromJson(p.toJson()); }
        check(close(saved.track(track)->volume, 0.5f) && saved.lfos.size() == 1 && saved.lfos[0].values == p.lfos[0].values, "it is saved, and the fader where it rests");
        { auto g = p.lock(); p.track(track)->volume = 0.3f; }       // the user moves it
        listen(4);
        a.engine().stop();
        check(close(p.track(track)->volume, 0.3f), "stopping gives the fader back where it was put");
        start();
        listen(2);
        { auto g = p.lock(); removeLfo(p, id); }
        listen(2);
        check(close(p.track(track)->volume, 0.3f), "without the LFO, it rests at once");
        a.engine().stop();
        { auto g = p.lock(); check(!addLfo(p, lfoParam(id, 2)) && !addLfo(p, QStringLiteral("tr/999/vol")), "an LFO moves neither an LFO nor what does not exist"); }
    }
    // The same song twice
    {
        fresh();
        { auto g = p.lock(); addLfo(p, volume.arg(track)); p.lfos.front().values[LfoP::Shape] = float(LfoShape::Drift); p.lfos.front().values[LfoP::Rate] = 6; }
        const auto play = [&] { a.engine().prepareOffline(48000); start(); auto x = listen(40); a.engine().stop(); return x; };
        const auto one = play(), two = play();
        // Except for the first instants, where the faders slide from where the last play left them
        check(std::equal(one.begin() + 128, one.end(), two.begin() + 128) && *std::max_element(one.begin() + 4800, one.end()) > 0, "random movements are the same each time the song plays");
    }
    // Macros
    {
        fresh();
        const QString macro = macroParam(2);
        {
            auto g = p.lock();
            check(link(p, 2, volume.arg(track)) && close(p.macros[2].value, 0.5f) && close(p.track(track)->volume, 0.5f), "the first setting gives its place to the macro");
            p.track(track)->pan = 0.2f;     // 60 % of its range
            link(p, 2, pan.arg(track));
            setValue(p, macro, p.macros[2].value);
            check(close(p.track(track)->pan, 0.2f), "linking another one makes nothing jump");
            p.macros[2].targets[1] = { pan.arg(track), 1.f, 0.f };
            setValue(p, macro, 0.75f);
            check(close(p.track(track)->volume, 0.75f) && close(p.track(track)->pan, -0.5f), "a macro moves its settings, backwards too");
            bool inside = true;             // whatever the rounding: they are the same once saved
            for (int i = 0; i <= 100; ++i)
                for (int k = 0; k <= 100; ++k) {
                    p.macros[5] = { {}, i / 100.f, { { volume.arg(track) } } };
                    p.track(track)->pan = k / 50.f - 1;
                    link(p, 5, pan.arg(track));
                    const MacroTarget& t = p.macros[5].targets.back();
                    inside &= t.from >= 0 && t.from <= 1 && t.to >= 0 && t.to <= 1;
                }
            p.macros[5] = {};
            check(inside, "ranges stay between 0 and 1");
            link(p, 2, pan.arg(track));
            p.track(track)->pan = -0.5f;
            check(!link(p, 2, macroParam(1)) && link(p, 4, pan.arg(track)) && p.macros[2].targets.size() == 1, "a setting follows one macro, and a macro none");
            unlink(p, 4, pan.arg(track));
            Clip c;                         // the macro opens in the arrangement
            c.id = p.newId();
            c.type = ClipType::Automation;
            c.track = MASTER_ID;
            c.paramId = macro;
            c.points = { { 0, 0.f }, { TICKS_PER_BAR, 1.f } };
            p.clips.push_back(c);
        }
        a.commit(QStringLiteral("test"));
        start();
        const auto x = listen(100);
        check(x[4000] < 0.01f && x[47000] > x[24000] && x[24000] > x[4000], "an automated macro moves its settings");
        a.engine().stop();
        check(close(p.track(track)->volume, 0.75f) && close(p.macros[2].value, 0.75f), "and everything comes back to rest");
        Project saved;
        saved.fromJson(p.toJson());
        check(saved.toJson() == p.toJson() && saved.macros[2].targets.size() == 1, "macros are saved");
        { auto g = p.lock(); addLfo(p, volume.arg(track)); p.removeTrack(track); }
        a.commit(QStringLiteral("Remove track"));
        check(p.macros[2].targets.empty() && p.lfos.empty(), "links go with their track");
        a.undo();
        check(p.macros[2].targets.size() == 1, "and come back with undo");
    }
    // Controllers
    {
        fresh();
        auto& midi = MidiLinks::instance();
        const QString id = volume.arg(track);
        const auto value = [&] { return p.track(track)->volume; };
        midi.learn(id);
        midi.control(0, 21, 10);
        check(midi.learning().isEmpty() && p.midiLinks.size() == 1 && close(value(), 0.5f), "a controller is learned, and nothing moves yet");
        midi.control(0, 21, 30);
        midi.control(1, 21, 64);
        check(close(value(), 0.5f), "it waits until it passes the value");
        midi.control(0, 21, 70);
        check(close(value(), 70 / 127.f), "then takes hold");
        midi.control(0, 21, 10);
        check(close(value(), 10 / 127.f), "and keeps it");
        { auto g = p.lock(); p.track(track)->volume = 0.9f; }
        midi.control(0, 21, 12);
        check(close(value(), 0.9f), "a value changed by hand is not lost");
        Project saved;
        saved.fromJson(p.toJson());
        check(saved.midiLinks.size() == 1 && MidiLinks::describe(saved, id) == QStringLiteral("CC 21, channel 1"), "controllers are saved");
        midi.forget(id);
        check(p.midiLinks.empty(), "and forgotten");
        // The pressure of the keys moves a setting up, and lets go of it
        const QString macro = QStringLiteral("macro/0/0");
        for (const QString& id : { id, macro }) {
            { auto g = p.lock(); p.track(track)->volume = 0.6f; }
            const ParamRef ref = resolveParam(p, id);
            if (!ref.valid()) { check(false, "a setting to press"); continue; }
            const float rest = *ref.value, from = ref.norm();
            a.commit(QStringLiteral("test"));
            midi.learn(id);
            midi.pressure(0, 12);
            check(!midi.learning().isEmpty(), "a light touch is not learned");
            midi.pressure(0, 80);
            check(midi.learning().isEmpty() && *ref.value == rest && MidiLinks::describe(p, id).startsWith(QStringLiteral("Pressure")), "the pressure of the keys is learned");
            midi.pressure(0, 0);
            midi.pressure(0, 64);
            check(close(ref.norm(), from + (1 - from) * 64 / 127.f), "it moves the setting up from where it rests");
            midi.pressure(0, 127);
            check(close(ref.norm(), 1), "to the end");
            midi.pressure(0, 0);
            check(*ref.value == rest, "and gives it back");
            midi.forget(id);
        }
        // A pad launches a clip, and is not played
        int clip;
        { auto g = p.lock(); clip = p.addNoteClip(p.tracks.front().id, 0, TICKS_PER_BAR).id; }
        a.notifyChanged(true);
        a.commit(QStringLiteral("clip"));
        check(!midi.usesNote(9, 36), "pads play until they are told to launch");
        midi.learn(live::clipParam(clip));
        check(midi.usesNote(9, 40), "the next pad is waited for");
        midi.note(9, 36);
        check(midi.usesNote(9, 36) && !midi.usesNote(9, 40) && !midi.usesNote(0, 36) && MidiLinks::describe(p, live::clipParam(clip)).startsWith(QStringLiteral("Pad C")), "a pad is learned");
        midi.note(9, 36);
        check(a.engine().isLive() && a.engine().launched().begin()->second.next == clip, "it launches its clip");
        a.engine().stop();
        Project again;
        check(again.fromJson(p.toJson()) && again.midiLinks.size() == 1 && again.midiLinks[0].control == MidiLink::NOTE + 36, "and is saved");
        { auto g = p.lock(); p.removeClip(clip); p.pruneLinks(); }
        a.notifyChanged(true);
        check(!midi.usesNote(9, 36), "without its clip, the pad plays again");
    }
    // The notes sent to machines
    {
        using E = MachineEvent;
        MachinePlayer player;
        std::vector<MachinePlayer::Message> out;
        // "90 60 127" for each message, with its port
        const auto said = [&] {
            QStringList l;
            for (const auto& m : out) l << QStringLiteral("%1:%2 %3 %4").arg(m.port).arg(int(m.bytes[0]), 0, 16).arg(int(m.bytes[1])).arg(int(m.bytes[2]));
            out.clear();
            return l.join(QStringLiteral(", "));
        };
        player.aim({ { 1, { 7, 0 } }, { 2, { 7, 9 } } }, out);
        player.take({ E::Off, 1, 60, 5, 0, 2.0 }, out);
        player.take({ E::On, 1, 60, 5, 1, 1.0 }, out);
        player.take({ E::On, 2, 36, 6, 0.5f, 1.0 }, out);
        player.take({ E::On, 3, 40, 8, 1, 1.0 }, out);
        player.advance(0.999, out);
        const bool early = said().isEmpty();
        player.advance(1.0, out);
        const QString one = said();
        player.advance(5, out);
        check(early && one == QStringLiteral("7:90 60 127, 7:99 36 64") && said() == QStringLiteral("7:80 60 0"), "a machine gets each note when it is heard, on its channel");
        // The same key again before its end
        player.take({ E::On, 1, 60, 10, 1, 6.0 }, out);
        player.take({ E::On, 1, 60, 11, 1, 6.5 }, out);
        player.take({ E::Off, 1, 60, 10, 0, 6.6 }, out);
        player.advance(6.7, out);
        const QString again = said();
        player.take({ E::Off, 1, 60, 11, 0, 7.0 }, out);
        player.advance(7, out);
        check(again == QStringLiteral("7:90 60 127, 7:80 60 0, 7:90 60 127") && said() == QStringLiteral("7:80 60 0"), "a key struck again is not cut by the end of the note before");
        player.take({ E::On, 1, 64, 12, 0.001f, E::NOW }, out);
        const QString hand = said();
        player.aim({ { 1, { 8, 0 } } }, out);
        const QString moved = said();
        player.take({ E::On, 1, 65, 13, 1, E::NOW }, out);
        player.take({ E::On, 1, 66, 14, 1, 9 }, out);
        said();
        player.take({ E::Silence }, out);
        player.advance(20, out);
        check(hand == QStringLiteral("7:90 64 1") && moved.contains(QStringLiteral("7:80 64 0")) && moved.contains(QStringLiteral("7:89 36 0")) && said() == QStringLiteral("8:80 65 0"), "no note stays on a machine that is changed, or when the song stops");
        player.take({ E::Bend, 1, 0, 0, 1, E::NOW }, out);
        player.take({ E::Bend, 1, 0, 0, 0, E::NOW }, out);
        player.take({ E::Modulation, 1, 0, 0, 0.5f, E::NOW }, out);
        check(said() == QStringLiteral("8:e0 127 127, 8:e0 0 64, 8:b0 1 64"), "the wheels go with them");
        // The time of the sound, from blocks that come late: 5 ms each, one in three late by 4 ms
        MachineFeed feed;
        double worst = 0;
        for (int i = 0; i < 4000; ++i) {
            feed.tell(50 + i * 0.005 + (i % 3 ? 0 : 0.004), i * 0.005);
            if (i > 5) worst = std::max(worst, std::abs(feed.began() - 50));
        }
        feed.tell(75, 20);
        check(worst < 0.0002 && std::abs(feed.began() - 55) < 1e-9, "blocks that come late do not make the notes late, a cut in the sound does");
    }
    // The clock sent to machines, as the song gives its place: by leaps of a block
    {
        struct Sent { double at; ClockFollower::Message m; };
        struct Machine {
            ClockFollower clock;
            std::vector<Sent> sent;
            double now = 100, song = 0, block = 512 / 48000.0, due = 100;
            void run(double seconds, bool playing, double bpm, double late = 0, double loopEnd = 1e9, double loopStart = 0) {
                std::vector<ClockFollower::Message> out;
                for (const double end = now + seconds; now < end; now += 0.001) {
                    if (due <= now) { due += block; if (playing) { song += block * bpm * 1.6; if (song >= loopEnd) song += loopStart - loopEnd; } }
                    out.clear();
                    clock.advance(now, playing, song, late, bpm, 384, out);
                    for (const auto& m : out) sent.push_back({ now, m });
                }
            }
            int count(uint8_t status) const { return int(std::count_if(sent.begin(), sent.end(), [&](const Sent& s) { return s.m.status == status; })); }
            double first(uint8_t status) const { for (const Sent& s : sent) if (s.m.status == status) return s.at; return -1; }
            // The longest and the shortest time between two ticks since a moment
            std::pair<double, double> gaps(double since) const {
                double last = -1, low = 1, high = 0;
                for (const Sent& s : sent) if (s.m.status == ClockFollower::TICK && s.at >= since) { if (last >= 0) { low = std::min(low, s.at - last); high = std::max(high, s.at - last); } last = s.at; }
                return { low, high };
            }
        };
        using F = ClockFollower;
        Machine m;
        m.run(1, false, 120);
        check(m.count(F::START) == 0 && std::abs(m.count(F::TICK) - 48) <= 1, "the clock gives the tempo while the song is stopped");
        m.sent.clear();
        m.run(8, true, 120);
        const auto [low, high] = m.gaps(m.first(F::START));
        const auto begun = std::find_if(m.sent.begin(), m.sent.end(), [](const Sent& s) { return s.m.status == F::START; });
        fprintf(stderr, "     %.4f to %.4f s between two ticks\n", low, high);
        check(m.count(F::START) == 1 && m.count(F::POSITION) == 0 && std::abs(m.count(F::TICK) - 8 * 48) <= 2, "24 ticks per beat from the start of the song");
        check(low > 0.0185 && high < 0.0232 && begun != m.sent.end() && std::next(begun)->m.status == F::TICK && std::next(begun)->at == begun->at, "as regular as a millisecond allows, with the first one right after the start");
        m.sent.clear();
        m.run(0.5, false, 120);
        check(m.count(F::STOP) == 1 && m.sent[0].at < 108.1 + 1.01, "it stops with the song");
        // From the middle
        m.song = 100;       // just after a sixteenth, which is 96
        m.run(0.2, false, 120);
        m.sent.clear();
        m.run(1, true, 120);
        check(m.count(F::POSITION) == 1 && m.sent[0].m.position == 4 && m.count(F::GO_ON) == 1 && m.count(F::START) == 0, "from the middle: the place, then on");
        m.run(0.2, false, 120);
        m.song = 110;
        m.run(0.2, false, 120);
        m.sent.clear();
        m.run(1, true, 120);
        const double waited = m.first(F::GO_ON) - m.first(F::POSITION);
        check(m.sent[0].m.position == 5 && waited > 0.03 && waited < 0.07, "between two sixteenths it waits for the next one");
        // Later by what the sound takes
        Machine l;
        l.run(0.1, false, 120);
        l.sent.clear();
        const double from = l.now;
        l.run(1, true, 120, 19.2);      // 100 ms
        check(l.count(F::START) == 1 && std::abs(l.first(F::START) - from - 0.1) < 0.02, "the machine starts when the song is heard");
        // Loops
        Machine o;
        o.run(0.1, false, 120);
        o.sent.clear();
        o.run(9, true, 120, 2, 384);
        check(o.count(F::START) == 1 && o.count(F::STOP) == 0 && std::abs(o.count(F::TICK) - 9 * 48) <= 3 && o.gaps(100.2).second < 0.03, "a loop of whole bars is not a jump");
        Machine h;
        h.song = 200;
        h.run(0.1, false, 120);
        h.sent.clear();
        h.run(3, true, 120, 2, 300, 200);
        check(h.count(F::STOP) >= 4 && h.count(F::GO_ON) >= 4, "another one is");
        // Tempo that changes, a song that begins with a count-in
        Machine t;
        t.run(0.1, false, 120);
        t.run(4, true, 120);
        t.sent.clear();
        t.run(4, true, 90);
        check(t.count(F::STOP) == 0 && std::abs(t.count(F::TICK) - 4 * 36) <= 2, "it follows the tempo");
    }
    // A VST3 plugin from elsewhere: one of ours, loaded as if the app did not know it
    {
        fresh();
        EffectSlot e;
        {
            auto g = p.lock();
            e.uid = p.newId();
            e.type = EffectType::Vst3;
            e.pluginPath = PluginManager::instance().nativeBundle(QStringLiteral("effect:Utility"));
            e.pluginName = QStringLiteral("Utility");
            p.track(track)->effects = { e };
            ++p.structureVersion;
        }
        a.notifyChanged(true);
        a.commit(QStringLiteral("test"));
        const QString prefix = QStringLiteral("fx/%1/%2/v/").arg(track).arg(e.uid);
        PluginInstance* plugin = a.engine().pluginOf(prefix);
        check(plugin != nullptr, "an unknown VST3 plugin is loaded");
        if (plugin) {
            const auto all = plugin->parameters();
            const auto it = std::find_if(all.begin(), all.end(), [](const PluginParam& x) { return x.name == QStringLiteral("Gain"); });
            check(it != all.end() && !plugin->parameterText(it->id, 0.5).isEmpty(), "it tells its settings, and writes their values");
            const PluginParam gain = it != all.end() ? *it : PluginParam {};
            const auto heard = [&] { start(); const auto x = listen(20); a.engine().stop(); return x.back(); };
            const float before = heard();
            plugin->editLikeWindow(gain.id, 0.0);
            check(before > 0.05f && heard() < before * 0.2f, "a knob turned in its window is heard");
            plugin->editLikeWindow(gain.id, gain.info().toNorm(gain.value));
            PluginSettings settings;
            settings.setPrefix(prefix);
            a.engine().pollPlugins();
            plugin->editLikeWindow(gain.id, gain.info().toNorm(gain.value));
            a.engine().pollPlugins();
            check(settings.lastMoved() == gain.name, "the last one that moved is offered");
            settings.addLastMoved();
            const QString id = prefix + QString::number(gain.id);
            check(settings.knobs().size() == 1 && resolveParam(p, id).valid() && settings.lastMoved().isEmpty(), "and gets a knob in the app");
            a.commit(QStringLiteral("test"));
            const float rest = p.track(track)->effects[0].exposed[0].value;
            plugin->editLikeWindow(gain.id, 0.25);
            a.engine().pollPlugins();
            check(close(p.track(track)->effects[0].exposed[0].value, 0.25f) && a.isModified(), "the knob follows the window");
            a.undo();
            check(close(p.track(track)->effects[0].exposed[0].value, rest) && std::abs(heard() - before) < 0.01f, "undo turns it back, and it is heard");
            {
                auto g = p.lock();
                addLfo(p, id);
                p.lfos.front().values[LfoP::Shape] = float(LfoShape::Square);
                p.lfos.front().values[LfoP::Rate] = 5;
                p.lfos.front().values[LfoP::Depth] = 1.f;
            }
            start();
            const auto x = listen(50);
            check(x[10000] > x[22000] * 2 && x[10000] > before, "an LFO moves a setting of the plugin");
            a.engine().pollPlugins();
            a.engine().stop();
            check(close(p.track(track)->effects[0].exposed[0].value, rest), "which comes back to rest");
            Project saved;
            saved.fromJson(p.toJson());
            check(saved.toJson() == p.toJson() && resolveParam(saved, id).label.endsWith(gain.name), "the knobs of plugins are saved");
            { auto g = p.lock(); p.removePluginParam(id); }
            check(p.lfos.empty() && !resolveParam(p, id).valid(), "a knob that is removed takes its LFO away");
        }
    }
    // A copy of a track moves like the original
    {
        fresh();
        EffectSlot e;
        int copy;
        {
            auto g = p.lock();
            e.uid = p.newId();
            e.type = EffectType::Filter;
            e.params = defaultValues(effectParams(e.type));
            p.track(track)->effects = { e };
            addLfo(p, QStringLiteral("fx/%1/%2/1").arg(track).arg(e.uid));
            link(p, 1, volume.arg(track));
        }
        a.notifyChanged(true);
        copy = duplicateTrack(track);
        const int uid = p.track(copy)->effects.front().uid;
        check(p.lfos.size() == 2 && p.lfos[1].id != p.lfos[0].id && p.lfos[1].param == QStringLiteral("fx/%1/%2/1").arg(copy).arg(uid) &&
              p.macros[1].targets.size() == 2 && p.macros[1].targets[1].param == volume.arg(copy), "a duplicated track keeps its LFOs and macros");
    }
    // Pitch bend: the note that is heard, on every instrument
    {
        const QString sine = dir.filePath(QStringLiteral("sine.wav"));
        {
            std::vector<float> x(96000);
            for (size_t i = 0; i < x.size(); ++i) x[i] = 0.4f * float(std::sin(double(i) * 2 * M_PI * 261.6256 / 48000));
            SampleCache::writeWav(sine, x.data(), x.data(), int(x.size()), 48000, 32);
        }
        auto instruments = nativeInstruments();
        instruments.insert(instruments.begin(), InstrumentType::Sampler);
        for (const InstrumentType type : instruments) {
            a.newProject(QStringLiteral("halfstar.basic"));
            int id;
            {
                auto g = p.lock();
                p.clear();
                p.master.effects.clear();
                Track& t = p.addTrack(TrackKind::Instrument, type, QStringLiteral("Bent"));
                id = t.id;
                if (type == InstrumentType::Sampler) { t.samplePath = sine; t.params[SamplerP::RootKey] = 60; }
                Note n;
                n.length = TICKS_PER_BAR;
                n.key = 60;
                p.pattern(p.addNoteClip(id, 0, TICKS_PER_BAR).patternId)->notes = { n };
            }
            a.notifyChanged(true);
            const auto heard = [&](float bend, float wheel) {
                { auto g = p.lock(); p.track(id)->bend = bend; }
                a.engine().setLiveBend(id, wheel);
                a.engine().prepareOffline(48000);
                start();
                Sample s;
                s.sampleRate = 48000;
                s.left = listen(90);
                s.right = s.left;
                a.engine().stop();
                a.engine().setLiveBend(id, 0.f);
                listen(200);
                return analysis::note(s);
            };
            const double plain = heard(0, 0), up = heard(3, 0), wheel = heard(0, -2);
            const bool ok = plain > 0 && std::abs(up - plain - 3) < 0.25 && std::abs(wheel - plain + 2) < 0.25;
            if (!ok) fprintf(stderr, "     %s: %.2f, bent %.2f, wheel %.2f\n", qPrintable(instrumentName(type)), plain, up, wheel);
            check(ok, qPrintable(QStringLiteral("pitch bend: %1").arg(instrumentName(type))));
        }
        Project saved;
        saved.fromJson(p.toJson());
        check(resolveParam(p, QStringLiteral("tr/%1/bend").arg(p.tracks.front().id)).valid() && saved.toJson() == p.toJson(), "the bend of a track is a setting like the others");
    }
    // Moves of the hands that become automation
    {
        std::vector<AutoPoint> line;
        for (int i = 0; i <= 100; ++i) line.push_back({ i * 10, i < 50 ? i / 50.f : 1.f });
        automation::simplify(line, 0.004f);
        check(line.size() == 3 && std::abs(line[1].tick - 500) <= 10, "a straight move needs two points");

        fresh();
        { auto g = p.lock(); p.loopEnd = 2 * TICKS_PER_BAR; p.clips.front().length = 4 * TICKS_PER_BAR; }
        a.notifyChanged(true);
        a.commit(QStringLiteral("test"));
        auto& hands = Gestures::instance();
        const QString id = volume.arg(track);
        const auto curve = [&]() -> const Clip* { for (const Clip& c : p.clips) if (c.type == ClipType::Automation) return &c; return nullptr; };
        const auto at = [&](double tick) { const Clip* c = curve(); return c ? automation::valueAt(c->points, tick - c->start + c->offset) : -1.f; };
        start();
        listen(20);
        hands.set(id, 0.4f, true);
        hands.release(id);
        check(!curve() && close(p.track(track)->volume, 0.4f), "without writing, a knob is only a knob");
        { auto g = p.lock(); p.track(track)->volume = 0.5f; }
        listen(2);
        hands.setWriting(true);
        // From 0.5 s (beat 2) to 1 s, down to 0.1
        listen(28);
        for (int i = 0; i <= 50; ++i) { hands.set(id, 0.5f - 0.4f * i / 50.f, true); listen(1); }
        check(p.track(track)->volume < 0.11f, "the hand is heard while it writes");
        hands.release(id);
        check(curve() && curve()->start == 0 && curve()->length == TICKS_PER_BAR && close(at(10), 0.5f) && std::abs(at(144) - 0.3f) < 0.03f && std::abs(at(300) - 0.1f) < 0.02f, "a move is written where it was made");
        check(curve() && curve()->points.size() < 12, "with few points");
        listen(20);
        check(p.track(track)->volume < 0.11f, "and the song goes on from there");
        a.engine().stop();
        check(close(p.track(track)->volume, 0.5f), "the fader rests where it was");
        const float early = at(110), late = at(300);
        // Another move over a part of it
        start();
        listen(65);
        hands.set(id, 0.9f, true);
        listen(10);
        hands.set(id, 0.9f, true);
        a.engine().stop();
        check(std::abs(at(135) - 0.9f) < 0.02f && close(at(110), early) && close(at(300), late), "a second move replaces only what is under it");
        a.undo();
        check(std::abs(at(135) - 0.9f) > 0.3f, "and it is undone at once");
        // Over the end of the loop
        fresh();
        start();
        listen(190);
        hands.set(id, 0.8f, true);
        listen(5);
        hands.set(id, 0.8f, true);
        listen(15);
        hands.set(id, 0.2f, true);
        hands.release(id);
        check(p.clips.size() == 2 && close(at(383), 0.8f) && close(at(0), 0.8f) && close(at(200), 0.5f), "a move goes on when the loop starts again");
        a.engine().stop();
        // A macro, and what it takes along
        fresh();
        { auto g = p.lock(); link(p, 0, id); }
        start();
        listen(10);
        hands.set(macroParam(0), 0.9f, true);
        listen(5);
        check(close(p.track(track)->volume, 0.9f), "a macro takes its settings along while it is written");
        hands.release(macroParam(0));
        a.engine().stop();
        check(close(p.track(track)->volume, 0.5f) && close(p.macros[0].value, 0.5f) && curve() && curve()->paramId == macroParam(0), "and they come back to rest together");
        hands.setWriting(false);
    }
    // Another instrument on the track: its settings are others
    {
        fresh();
        int synth;
        { auto g = p.lock(); synth = p.addTrack(TrackKind::Instrument, InstrumentType::Synth, QStringLiteral("Lead")).id; }
        const QString param = QStringLiteral("tr/%1/p/3").arg(synth);
        { auto g = p.lock(); addLfo(p, param); link(p, 0, param); addLfo(p, volume.arg(synth)); }
        a.notifyChanged(true);
        dropOnTrack(synth, QStringLiteral("native:808"));
        check(p.track(synth)->type == InstrumentType::Bass808 && p.lfos.size() == 1 && p.macros[0].targets.empty(), "a new instrument is not moved by the links of the old one");
    }
    fprintf(stderr, failures ? "SELFTEST FAILED\n" : "SELFTEST OK\n");
    a.engine().shutdown();
    return failures;
}

} // namespace halfstar
