// The Song Builder plugin: the part of each track, the forms, and the clips of the song
#include "SongSelfTest.h"
#include "SongBuilder.h"
#include "core/App.h"
#include "core/Arranging.h"
#include "core/Extensions.h"
#include "core/Pads.h"
#include "core/Section.h"

#include <algorithm>
#include <cstdio>
#include <random>
#include <set>

namespace halfstar {

using namespace songform;

// The notes of a track between two ticks, from the first one
static std::vector<Note> heardBetween(const Project& p, int track, int from, int to) {
    std::vector<Note> out;
    for (Note n : arranging::songNotes(p, track)) if (n.start >= from && n.start < to) { n.start -= from; out.push_back(n); }
    return out;
}

int runSongSelfTest() {
    int failures = 0;
    const auto check = [&](bool ok, const char* what) { fprintf(stderr, "%s %s\n", ok ? "PASS" : "FAIL", what); failures += !ok; };
    auto& a = App::get();
    a.engine().prepareOffline();
    Project& p = a.project();
    constexpr int BAR = TICKS_PER_BAR, STEP = TICKS_PER_STEP;

    // Four bars: drums and a melody that repeat a pattern, chords written in two clips, a voice, and a filter that moves
    int kick, hat, bass, keys, lead, second, voice;
    const auto song = [&](TimeSignature meter) {
        a.newProject(QStringLiteral("halfstar.basic"));
        auto g = p.lock();
        p.clear();
        p.meter = meter;
        const int bar = p.meter.barTicks();
        p.loopStart = 0;
        p.loopEnd = 4 * bar;
        const auto track = [&](const char* name, InstrumentType type, int pattern, std::vector<int> chord) {
            const int id = p.addTrack(TrackKind::Instrument, type, QLatin1String(name)).id;
            Pattern* pat = p.pattern(p.addNoteClip(id, 0, 4 * bar, pattern).patternId);
            for (int t = 0; t < pattern; t += PPQ) for (const int k : chord) { Note n; n.start = t; n.key = k; n.length = PPQ; pat->notes.push_back(n); }
            return id;
        };
        kick = track("Kick", InstrumentType::Sampler, bar, { 60 });
        hat = track("Hi-hat", InstrumentType::Sampler, bar, { 60 });
        bass = track("Low", InstrumentType::Synth, 2 * bar, { 36 });
        keys = track("Warm", InstrumentType::Synth, 2 * bar, { 60, 64, 67 });
        lead = track("Bells", InstrumentType::Synth, 4 * bar, { 79 });
        second = track("Flute", InstrumentType::Synth, 4 * bar, { 84 });
        for (Clip& c : p.clips) if (c.track == keys) c.length = 2 * bar;
        const Clip other = p.addNoteClip(keys, 2 * bar, 2 * bar, 2 * bar);
        for (const int k : { 57, 60, 64 }) { Note n; n.key = k; n.length = bar; p.pattern(other.patternId)->notes.push_back(n); }
        voice = p.addTrack(TrackKind::Audio, InstrumentType::Sampler, QStringLiteral("Take 1")).id;
        Clip c;
        c.id = p.newId(); c.type = ClipType::Audio; c.track = voice; c.length = 4 * bar; c.audioPath = QStringLiteral("take.wav"); c.tempoSync = false; c.fadeIn = 10; c.fadeOut = 20;
        p.clips.push_back(c);
        Clip m;
        m.id = p.newId(); m.type = ClipType::Automation; m.track = MASTER_ID; m.length = 4 * bar; m.paramId = QStringLiteral("tr/0/vol"); m.points = { { 0, 0.2f }, { 4 * bar, 0.8f } };
        p.clips.push_back(m);
    };
    song({ 4, 4 });
    a.notifyChanged(true);
    a.commit(QStringLiteral("test"));

    // What each track is, by its name or by its notes
    const auto list = songform::rows(p);
    const auto part = [&](int track) { for (const Row& r : list) if (r.track == track) return r.part; return Part::Drums; };
    check(list.size() == 7 && part(kick) == Part::Kick && part(hat) == Part::Hat && part(bass) == Part::Bass && part(keys) == Part::Chords && part(lead) == Part::Lead && part(voice) == Part::Voice, "the part of each track, by its name and by its notes");

    // Whatever the song is made of, no section is silent, and the chorus has everything
    {
        bool sounds = true, full = true;
        for (size_t mask = 1; mask < (size_t(1) << list.size()); ++mask) {
            std::vector<Row> some;
            for (size_t i = 0; i < list.size(); ++i) if (mask >> i & 1) some.push_back(list[i]);
            for (const Form& f : forms()) for (const bool shorter : { false, true }) {
                const Plan q = plan(some, f, shorter);
                for (size_t s = 0; s < q.sections.size(); ++s) {
                    const auto in = std::count(q.cells[s].begin(), q.cells[s].end(), int(In));
                    sounds &= in > 0;
                    if (q.sections[s].name == "Chorus" || q.sections[s].name == "Drop") full &= in == long(some.size());
                }
            }
        }
        check(sounds, "no section is silent, whatever the tracks");
        check(full, "everything plays in a chorus");
        const Plan q = plan(list, forms()[0], false);
        const auto cell = [&](size_t s, int track) { for (size_t i = 0; i < list.size(); ++i) if (list[i].track == track) return q.cells[s][i]; return -1; };
        check(cell(0, keys) == In && cell(0, lead) == Late && cell(0, second) == Out && cell(0, kick) == Out && cell(2, kick) == In && cell(2, lead) == Out, "an intro without drums, a verse without the melody");
    }

    // The song
    const size_t patterns = p.patterns.size();
    const int steps = int(a.history().size());
    std::vector<std::vector<Note>> loop;
    for (const int t : { kick, hat, bass, keys, lead, second }) loop.push_back(heardBetween(p, t, 0, 4 * BAR));
    SongBuilder b;
    int opened = 0;
    QObject::connect(&b, &SongBuilder::openRequested, [&] { ++opened; });
    b.start();
    check(opened == 1 && !b.more() && !b.after() && b.rows().size() == 7 && b.sections().size() == 8, "the window opens on the loop section");
    check(b.length() == "2:56  ·  88 bars", "the length of the song is told");
    b.build();
    check(int(a.history().size()) == steps + 1, "one step of the history");
    check(p.songLengthTicks() == 88 * BAR && p.markers.size() == 8 && p.markers[1].name == "Chorus" && p.markers[1].tick == 8 * BAR && !p.looping, "sections are named, one after the other");
    check(p.loopStart == 8 * BAR && p.loopEnd == 12 * BAR, "the section to work on is a chorus");
    check(p.patterns.size() == patterns, "copies are linked to the notes of the loop");
    {
        bool same = true;
        size_t i = 0;
        for (const int t : { kick, hat, bass, keys, lead, second }) { for (const int at : { 8, 12 }) same &= heardBetween(p, t, at * BAR, (at + 4) * BAR) == loop[i]; ++i; }
        check(same, "a chorus sounds as the loop did, each time it repeats");
        check(heardBetween(p, kick, 0, 8 * BAR).empty() && heardBetween(p, lead, 0, 4 * BAR).empty() && heardBetween(p, lead, 4 * BAR, 8 * BAR) == loop[4], "the melody comes in halfway through the intro");
        const auto before = heardBetween(p, kick, 28 * BAR, 32 * BAR);
        check(before.size() == 15 && before.back().start == 4 * BAR - 2 * PPQ && heardBetween(p, bass, 28 * BAR, 32 * BAR) == loop[2], "the drums stop for the last beat before a chorus, not the bass");
        std::set<int> kicks;
        for (const Clip& c : p.clips) if (c.track == kick) kicks.insert(c.start);
        check(kicks.size() == 5, "a track that repeats is one clip for each section");
    }
    {
        bool overlap = false, inside = true;
        std::vector<Clip> moves;
        for (const Clip& c : p.clips) {
            if (c.track == voice) inside &= c.length == 4 * BAR && c.offset == 0 && c.start % (4 * BAR) == 0 && c.fadeIn == 10 && c.fadeOut == 20;
            if (c.type == ClipType::Automation) moves.push_back(c);
            for (const Clip& d : p.clips) overlap |= c.id != d.id && c.track == d.track && c.type == d.type && c.start < d.start + d.length && d.start < c.start + c.length;
        }
        check(!overlap, "no clip covers another one");
        check(inside, "recordings are whole");
        check(moves.size() == 22 && moves[0].points.size() == 2, "what moves on the master goes on all along");
    }
    a.undo();
    check(p.songLengthTicks() == 4 * BAR && p.clips.size() == 9 && p.markers.empty(), "undo brings the loop back");

    // Changed by hand, after what is there
    b.start();
    b.setForm(4);
    b.setAfter(true);
    b.setBreath(2);
    b.setBars(1, 3);
    b.rename(1, QStringLiteral("Bridge"));
    b.duplicateSection(0);
    b.moveSection(0, 1);
    b.removeSection(3);
    b.toggle(2, 0);
    b.toggle(2, 0);
    b.toggle(9, 0);
    b.removeSection(-1);
    const auto now = b.sections();
    check(now.size() == 3 && now[2].toMap()["name"] == "Bridge" && now[2].toMap()["bars"] == 3 && now[2].toMap()["cells"].toList()[0] == int(Late), "sections are changed, added and removed");
    b.build();
    check(p.songLengthTicks() == 23 * BAR && p.markers.front().tick == 4 * BAR && heardBetween(p, kick, 0, 4 * BAR) == loop[0] && heardBetween(p, kick, 4 * BAR, 8 * BAR) == loop[0], "written after what was there, which stays");
    check(heardBetween(p, kick, 20 * BAR, 22 * BAR).empty() && heardBetween(p, kick, 22 * BAR, 23 * BAR).size() == 4, "three bars: the kick comes in for the last one, in its place");
    b.start();
    check(b.more() && b.after(), "what is already arranged is not replaced by default");

    // A drum fill before each chorus, on a snare then on drum pads
    for (const bool pads : { false, true }) {
        song({ 4, 4 });
        int snare;
        std::vector<Note> beat;
        {
            auto g = p.lock();
            snare = p.addTrack(TrackKind::Instrument, pads ? InstrumentType::DrumPads : InstrumentType::Sampler, pads ? QStringLiteral("Kit") : QStringLiteral("Snare")).id;
            if (pads) { p.track(snare)->padSamples = { QStringLiteral("Kick.wav"), QStringLiteral("Snare.wav") }; }
            Pattern* pat = p.pattern(p.addNoteClip(snare, 0, 4 * BAR, 2 * BAR).patternId);
            for (int i = 0; i < 4; ++i) { Note n; n.start = PPQ + i * 2 * PPQ; n.key = pads ? pads::keyOf(1) : 60; pat->notes.push_back(n); }
            if (pads) for (int i = 0; i < 8; ++i) { Note n; n.start = i * PPQ; n.key = pads::keyOf(0); pat->notes.push_back(n); }
            beat = heardBetween(p, snare, 0, 4 * BAR);
            Options o;
            o.breath = Breath::Fill;
            write(p, plan(songform::rows(p), forms()[0], false), o);
            const auto last = heardBetween(p, snare, 31 * BAR, 32 * BAR), usual = heardBetween(p, snare, 24 * BAR, 28 * BAR), chorus = heardBetween(p, snare, 32 * BAR, 36 * BAR);
            const auto fills = std::count_if(last.begin(), last.end(), [&](const Note& n) { return n.key == (pads ? pads::keyOf(1) : 60); });
            const auto kicks = std::count_if(last.begin(), last.end(), [&](const Note& n) { return pads && n.key == pads::keyOf(0); });
            check(fills == 8 && last.back().start >= BAR - STEP && kicks == (pads ? 4 : 0), pads ? "on drum pads, the snare fills and the kick goes on" : "the snare plays faster and faster before a chorus");
            check(usual == beat && chorus == beat, "and as usual the rest of the time");
        }
        a.notifyChanged(true);
    }

    // Whatever is chosen on the grid: clips have a length, stay in the song and never cover each other
    {
        std::minstd_rand random(11);
        const auto draw = [&random](int n) { return int((random() >> 4) % unsigned(n)); };
        bool sound = true;
        for (int round = 0; round < 150 && sound; ++round) {
            song(round % 3 ? TimeSignature { 4, 4 } : TimeSignature { 7, 8 });
            auto g = p.lock();
            const int bar = p.meter.barTicks();
            p.addTrack(TrackKind::Instrument, InstrumentType::Sampler, QStringLiteral("Snare"));
            p.pattern(p.addNoteClip(p.tracks.back().id, 0, 4 * bar, bar).patternId)->notes = { Note {} };
            p.loopStart = draw(3) * bar;
            p.loopEnd = p.loopStart + (1 + draw(3)) * bar;
            Plan q = plan(songform::rows(p), forms()[size_t(draw(int(forms().size())))], draw(2));
            for (size_t s = 0; s < q.sections.size(); ++s) {
                q.sections[s].bars = 1 + draw(9);
                q.sections[s].breath = draw(2);
                for (int& cell : q.cells[s]) cell = draw(3);
            }
            const int before = p.songLengthTicks();
            Options o { Breath(draw(4)), draw(2) == 1 };
            const int origin = write(p, q, o);
            const int end = origin + q.bars() * bar;
            sound &= origin == (o.after ? before : 0);
            for (const Clip& c : p.clips) {
                if (c.start < origin) continue;
                sound &= c.length > 0 && c.offset >= 0 && c.start + c.length <= end && (c.type != ClipType::Notes || p.pattern(c.patternId));
                for (const Clip& d : p.clips) sound &= c.id == d.id || c.track != d.track || c.type != d.type || d.start < origin || c.start >= d.start + d.length || d.start >= c.start + c.length;
            }
            if (!sound) fprintf(stderr, "     round %d\n", round);
        }
        check(sound, "whatever is chosen on the grid, the song holds together");
        a.notifyChanged(true);
    }

    // A loop in the middle of the song, that cuts its clips; three beats in a bar
    song({ 3, 4 });
    {
        auto g = p.lock();
        const int bar = p.meter.barTicks();
        p.loopStart = bar;
        p.loopEnd = 3 * bar;
        const auto wanted = heardBetween(p, lead, bar, 3 * bar), chords = heardBetween(p, keys, bar, 3 * bar);
        Plan q = plan(songform::rows(p), forms()[4], false);
        write(p, q, {});
        check(p.songLengthTicks() == 20 * bar && heardBetween(p, lead, 0, 2 * bar) == wanted && heardBetween(p, keys, 2 * bar, 4 * bar) == chords, "part of longer clips, in three beats");
        const auto take = std::find_if(p.clips.begin(), p.clips.end(), [&](const Clip& c) { return c.track == voice; });
        check(take != p.clips.end() && take->offset == bar && take->length == 2 * bar && take->fadeIn == 0, "a recording is read from where the loop begins");
    }
    a.notifyChanged(true);

    // Nothing to build from
    {
        auto g = p.lock();
        p.clear();
    }
    a.notifyChanged(true);
    opened = 0;
    b.start();
    b.build();
    check(opened == 0 && p.clips.empty(), "an empty loop section makes no song");
    failures += runFeelSelfTest();
    failures += runTransitionSelfTest();
    failures += runVariationSelfTest();
    failures += runKeyChangeSelfTest();
    failures += runIdeaSelfTest();
    failures += runChopSelfTest();
    failures += runChoirSelfTest();
    failures += runEarSelfTest();
    failures += runMoveSelfTest();
    fprintf(stderr, failures ? "%d failed\n" : "All good\n", failures);
    return failures;
}

} // namespace halfstar
