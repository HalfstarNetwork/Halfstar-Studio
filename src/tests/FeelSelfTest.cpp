// The Feel plugin: the timing and the accents of hits, found and given back
#include "SongSelfTest.h"
#include "FeelBoard.h"
#include "audio/Sample.h"
#include "core/App.h"
#include "core/Arranging.h"
#include "core/StepTools.h"

#include <QTemporaryDir>
#include <cmath>
#include <cstdio>
#include <random>
#include <set>

namespace halfstar {

int runFeelSelfTest() {
    int failures = 0;
    const auto check = [&](bool ok, const char* what) { fprintf(stderr, "%s %s\n", ok ? "PASS" : "FAIL", what); failures += !ok; };
    constexpr int BAR = TICKS_PER_BAR, STEP = TICKS_PER_STEP;
    constexpr int SR = 48000;
    const auto pattern = [](std::vector<int> steps, int length) { Pattern p; p.length = length; for (const int s : steps) { Note n; n.start = s * STEP; n.velocity = 0.6f; p.notes.push_back(n); } return p; };
    const auto near = [](float a, float b, float by) { return std::abs(a - b) <= by; };

    // Hits to a feel, and back to notes
    {
        std::vector<feel::Hit> hits;
        for (int s = 0; s < 32; s += 1) hits.push_back({ double(BAR + s * STEP + 3 + (s % 4 == 2 ? 5 : 0)), s % 4 == 0 ? 0.9f : 0.45f });
        const feel::Feel f = feel::fromHits(hits, BAR, 2 * BAR, BAR);
        check(f.steps() == 32 && near(f.late[0], 0, 0.01f) && near(f.late[2], 5, 0.01f) && near(f.late[30], 5, 0.01f) && near(f.late[1], 0, 0.01f), "what is late all along is not a feel, what is late against the beat is");
        check(f.loud[0] > 1.4f && f.loud[2] < 0.9f, "accents, against the average");
        Pattern p = pattern({ 0, 2, 4, 6 }, BAR);
        feel::apply(p, 0, f, 1, 0);
        check(p.notes[0].start == 0 && p.notes[1].start == 2 * STEP + 5 && p.notes[2].start == 4 * STEP && p.notes[1].velocity == 0.6f, "the timing alone");
        p = pattern({ 0, 2 }, BAR);
        feel::apply(p, 0, f, 0, 1);
        check(p.notes[1].start == 2 * STEP && p.notes[0].velocity > 0.8f && p.notes[1].velocity < 0.55f, "the accents alone");
        p = pattern({ 0, 2 }, BAR);
        feel::apply(p, STEP, f, 1, 0);
        check(p.notes[0].start == 0 && p.notes[1].start == 2 * STEP, "steps are counted from the bars of the song, not from the clip");
        p = pattern({ 0, 1, 2 }, BAR);
        p.swing = 1;
        p.notes[2].start += 2;
        feel::apply(p, 0, f, 0.5f, 0);
        check(near(p.swing, 0.5f, 1e-6f) && near(float(p.notes[2].start - 2 * STEP), 3.5f, 0.51f), "halfway between what it was and the feel");
        feel::apply(p, 0, feel::known()[0], 1, 1);
        check(p.swing == 0 && p.notes[1].start == STEP && p.notes[2].start == 2 * STEP, "straight puts all on the grid");
        check(feel::fromHits({ { 0, 1 }, { 24, 1 } }, 0, BAR, BAR).steps() == 0 && feel::fromHits({}, 0, BAR, BAR).steps() == 0, "too few hits tell nothing");
        const feel::Feel three = feel::fromHits({ { 0, 1 }, { 100, 1 }, { 196, 1 }, { 288, 1 }, { 388, 1 } }, 0, 288, 288);
        check(three.steps() == 12 && near(three.late[4], 4, 0.01f), "three beats in a bar");
        bool fine = true;
        for (const auto& k : feel::known()) {
            fine &= k.steps() == 16 && k.loud.size() == 16;
            for (const float x : k.late) fine &= std::abs(x) <= 11;
        }
        check(fine && feel::known()[4].name == "Swing 66 %" && near(feel::known()[4].late[1], 7.7f, 0.1f), "those that come with it");
    }

    // Rhythms written on a row of the Sequencer
    {
        const auto places = [&](const Pattern& p) { std::set<int> out; for (const Note& n : p.notes) out.insert(n.start / STEP); return out; };
        Pattern p = pattern({ 1, 2, 3 }, BAR);
        steps::spread(p, 3, 8, 60);
        check(places(p) == std::set<int> { 0, 3, 6, 8, 11, 14 } && p.notes.size() == 6, "three hits in eight steps, twice in a bar");
        bool even = true;
        for (int over = 1; over <= 16; ++over) for (int hits = 1; hits <= over; ++hits) {
            p.length = over * STEP;
            p.notes.clear();
            steps::spread(p, hits, over, 60);
            const std::set<int> at = places(p);
            int least = 99, most = 0;
            for (auto i = at.begin(); i != at.end(); ++i) { const int next = std::next(i) == at.end() ? *at.begin() + over : *std::next(i); least = std::min(least, next - *i); most = std::max(most, next - *i); }
            even &= int(p.notes.size()) == hits && at.count(0) && most - least <= 1;
        }
        check(even, "as far from each other as they can be, whatever their number");
        p = pattern({ 0, 4 }, BAR);
        p.notes[1].start += 3;
        steps::fill(p, 4, 60);
        check(p.notes.size() == 4, "a step that is late is not filled a second time");
        for (int how = 0; how < int(steps::Ending::Count); ++how) for (const int length : { 1, 6, 12, 16, 32 }) for (const int bar : { BAR, 288 }) {
            p = pattern({}, length * STEP);
            for (int i = 0; i < length; i += 2) p.notes.push_back(pattern({ i }, BAR).notes[0]);
            Note aside; aside.start = 40 * STEP; p.notes.push_back(aside);
            const int last = std::max(0, length * STEP - (how < 2 ? PPQ : bar));
            steps::ending(p, steps::Ending(how), 60, bar, 3);
            bool fine = std::count_if(p.notes.begin(), p.notes.end(), [](const Note& n) { return n.start == 40 * STEP; }) == 1;
            std::set<int> once;
            for (const Note& n : p.notes) fine &= once.insert(n.start).second && (n.start < length * STEP || n.start == 40 * STEP) && n.start % STEP == 0 && n.velocity > 0 && n.velocity <= 1;
            for (int i = 0; i * STEP < last; i += 2) fine &= once.count(i * STEP) == 1;
            if (!fine) { fprintf(stderr, "     ending %d, %d steps, bar of %d\n", how, length, bar); check(false, "a fill stays at the end"); }
        }
        p = pattern({ 0, 4, 8, 12 }, 2 * BAR);
        steps::ending(p, steps::Ending::BuildUp, 60, BAR, 1);
        check(places(p) == std::set<int> { 0, 4, 8, 12, 16, 20, 24, 26, 28, 29, 30, 31 } && p.notes.back().roll == 2 && p.notes.back().velocity > 0.9f, "faster and faster in the last bar, the rest is left alone");
        p = pattern({ 0, 4 }, BAR);
        p.notes[1].key = 61;
        steps::write(p, pattern({ 2, 6 }, BAR).notes, 61, true);
        check(p.notes.size() == 3 && p.notes[0].key == 60 && p.notes[2].key == 61, "what is generated on a pad leaves the other pads alone");
        steps::write(p, pattern({ 2, 6 }, BAR).notes, 48, false);
        check(p.notes.size() == 2 && p.notes[0].key == 48, "and is written on the key of the row");
    }

    // A record at 100 BPM: hats whose second and fourth sixteenth notes are 30 ms late, softer, in a file that begins 8 ms late
    QTemporaryDir dir;
    const QString record = dir.filePath(QStringLiteral("Hats.wav")), feels = dir.filePath(QStringLiteral("Feels.json"));
    {
        std::vector<float> wave(size_t(SR * 4.8), 0.f);
        std::minstd_rand random(5);
        std::uniform_real_distribution<float> noise(-1, 1);
        for (int s = 0; s < 32; ++s) {
            const int at = int((s * 0.15 + 0.008 + (s % 2 ? 0.03 : 0)) * SR);
            for (int i = 0; i < SR / 20 && at + i < int(wave.size()); ++i) wave[size_t(at + i)] += (s % 2 ? 0.2f : 0.8f) * noise(random) * std::exp(-float(i) / 300);
        }
        SampleCache::writeWav(record, wave.data(), wave.data(), int(wave.size()), SR, 24, nullptr);
    }
    auto& a = App::get();
    Project& p = a.project();
    a.newProject(QStringLiteral("halfstar.basic"));
    int hat, keys, clip;
    {
        auto g = p.lock();
        p.clear();
        p.bpm = 90;             // the record follows the tempo of the song
        p.loopStart = 2 * BAR;
        p.loopEnd = 4 * BAR;
        hat = p.addTrack(TrackKind::Instrument, InstrumentType::Sampler, QStringLiteral("Hi-hat")).id;
        p.pattern(p.addNoteClip(hat, 2 * BAR, 2 * BAR, BAR).patternId)->notes = pattern({ 0, 1, 2, 3, 4, 5, 6, 7 }, BAR).notes;
        keys = p.addTrack(TrackKind::Instrument, InstrumentType::Synth, QStringLiteral("Keys")).id;
        p.pattern(p.addNoteClip(keys, 2 * BAR, 2 * BAR, BAR).patternId)->notes = pattern({ 1, 5 }, BAR).notes;
        const int track = p.addTrack(TrackKind::Audio, InstrumentType::Sampler, QStringLiteral("Record")).id;
        Clip c;
        c.id = clip = p.newId(); c.type = ClipType::Audio; c.track = track; c.start = 8 * BAR; c.length = 2 * BAR; c.audioPath = record; c.sourceBpm = 100;
        p.clips.push_back(c);
    }
    a.notifyChanged(true);
    a.selectTrack(hat);
    a.commit(QStringLiteral("test"));
    const auto notes = [&](int track) { for (const Clip& c : p.clips) if (c.track == track) return p.pattern(c.patternId)->notes; return std::vector<Note> {}; };
    const auto before = notes(hat), others = notes(keys);
    const int steps = int(a.history().size());
    {
        FeelBoard b(feels);
        int opened = 0, closed = 0;
        QObject::connect(&b, &FeelBoard::openRequested, [&] { ++opened; });
        QObject::connect(&b, &FeelBoard::closeRequested, [&] { ++closed; });
        a.selectClip(0);
        b.startFromClip();
        check(opened == 0, "a clip is needed");
        a.selectClip(clip);
        b.startFromClip();
        check(opened == 1 && b.heard() && b.sources()[b.source()].contains(QStringLiteral("Hats")), "the feel of a recording that is elsewhere in the song");
        b.setTiming(1);
        b.setAccents(1);
        // 30 ms at 100 BPM are 4.8 ticks, at any tempo
        const auto now = notes(hat);
        fprintf(stderr, "     second sixteenth note: %d ticks late, velocity %.2f\n", now[1].start - STEP, now[1].velocity);
        check(now[0].start == 0 && std::abs(now[1].start - STEP - 5) <= 1 && std::abs(now[2].start - 2 * STEP) <= 1 && now[0].velocity > now[1].velocity * 1.5f, "is heard in the notes at once");
        check(notes(keys) == others, "on the drums only, to begin with");
        b.toggleTrack(keys);
        check(notes(keys)[0].start > STEP + 3, "and on the tracks that are chosen");
        b.toggleTrack(keys);
        check(notes(keys) == others, "or not any more");
        b.keep(QStringLiteral("  Dusty hats "));
        check(b.mine() && !b.heard() && b.sources()[b.source()] == "Dusty hats" && std::abs(notes(hat)[1].start - STEP - 5) <= 1, "a feel is kept under a name");
        b.cancel();
        check(notes(hat) == before && int(a.history().size()) == steps && closed == 1, "closed without a yes: the notes are as they were");
        b.cancel();
        check(closed == 1, "once");
    }
    {
        FeelBoard b(feels);
        b.start();
        const int mine = int(b.sources().indexOf(QStringLiteral("Dusty hats")));
        check(mine > 0 && b.sources().contains(QStringLiteral("From “Keys”")) && b.sources().contains(QStringLiteral("From “Hi-hat”")), "it is there in the next song, with those of the tracks");
        b.setSource(mine);
        b.setTiming(0.5);
        b.setAccents(0);
        b.accept();
        check(int(a.history().size()) == steps + 1 && notes(hat) != before && std::abs(notes(hat)[1].start - STEP - 2) <= 1 && notes(hat)[1].velocity == before[1].velocity, "applied halfway, one step of the history");
        a.undo();
        check(notes(hat) == before, "undo");
        b.start();
        b.setSource(4);
        { auto g = p.lock(); p.looping = !p.looping; }
        a.commit(QStringLiteral("Elsewhere"));
        b.cancel();
        check(notes(hat) == before && !p.looping, "what was done elsewhere meanwhile is kept, and only that");
        a.undo();
        a.undo();
        b.start();
        b.setSource(4);
        a.undo();
        check(notes(hat).empty() || notes(hat) == before, "undo while it is open closes it first");
        a.redo();
        b.start();
        b.setSource(int(b.sources().indexOf(QStringLiteral("Dusty hats"))));
        b.forget();
        check(!b.sources().contains(QStringLiteral("Dusty hats")) && feel::load(feels).empty(), "a feel that was kept is deleted");
        a.newProject(QStringLiteral("halfstar.basic"));
        b.setTiming(0.2);
        b.accept();
        check(true, "another project was opened in the meantime");
    }
    check(feel::load(dir.filePath(QStringLiteral("nothing.json"))).empty(), "no file yet");
    return failures;
}

} // namespace halfstar
