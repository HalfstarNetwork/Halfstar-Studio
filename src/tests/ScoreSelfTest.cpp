// The Score plugin: how notes are written down, MusicXML, and writing with the mouse and the keyboard
#include "ScoreSelfTest.h"
#include "MusicFont.h"
#include "MusicXml.h"
#include "ScoreView.h"
#include "core/App.h"
#include "core/PluginManager.h"
#include "net/Archive.h"
#include "quick/Hints.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QImage>
#include <QPainter>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <cstdio>
#include <set>

namespace halfstar {

using namespace score;

int runScoreSelfTest() {
    const Hints hints;                      // the editor talks to it
    int failures = 0;
    auto check = [&](bool ok, const char* what) { fprintf(stderr, "%s %s\n", ok ? "PASS" : "FAIL", what); failures += !ok; };
    auto& a = App::get();
    a.engine().prepareOffline();
    const auto* plugin = PluginManager::instance().find(QStringLiteral("HalfstarScore"));
    check(plugin && MusicFont::get().load(plugin->contentDir(QStringLiteral("Fonts/Bravura.otf"))) && !MusicFont::get().path(glyph::GClef).isEmpty(), "the music font");

    // Names of the notes
    {
        check(keySignature(0, ScaleType::Major) == 0 && keySignature(9, ScaleType::Minor) == 0 && keySignature(2, ScaleType::Major) == 2 && keySignature(5, ScaleType::Major) == -1 && keySignature(0, ScaleType::Minor) == -3, "key signatures: C, Am, D, F, Cm");
        bool same = true;
        for (int fifths = -6; fifths <= 6; ++fifths)
            for (int key = 0; key < 128; ++key) { const auto s = spell(key, fifths); same &= soundOf(s.diatonic, s.alter) == key && std::abs(s.alter) <= 2; }
        check(same, "every note is spelled with its own sound, in every key");
        check(spell(66, 2).diatonic == 38 && spell(66, 2).alter == 1 && spell(63, -3).diatonic == 37 && spell(63, -3).alter == -1, "F sharp in D, E flat in C minor");
        check(bottomLine(Clef::Treble) == 37 && bottomLine(Clef::Bass) == 25, "clefs: E on the lowest line, and G");
    }
    // The words of the song, under its notes
    {
        Project p;
        const int track = p.addTrack(TrackKind::Instrument, InstrumentType::Synth, QStringLiteral("Lead")).id;
        Pattern* pat = p.pattern(p.addNoteClip(track, 0, 4 * TICKS_PER_BAR, 4 * TICKS_PER_BAR).patternId);
        const auto note = [&](int start, int length) { Note n; n.start = start; n.length = length; n.key = 72; pat->notes.push_back(n); };
        for (int i = 0; i < 4; ++i) note(i * PPQ, PPQ);         // ci-ty lights burn...
        note(TICKS_PER_BAR, 4 * PPQ);
        for (int i = 0; i < 5; ++i) note(2 * TICKS_PER_BAR - PPQ / 4 + i * PPQ, PPQ);       // a little early
        p.lyrics = { { 1, 0, QStringLiteral("[Verse]") }, { 2, 0, QStringLiteral("City lights are burning tonight") }, { 3, 2 * TICKS_PER_BAR, QStringLiteral("Hold on") } };
        Options o;
        o.words = track;
        const Score s = read(p, { track }, 0, 4, o);
        QString sung;
        for (const Word& w : s.words) sung += QStringLiteral("%1:%2%3 ").arg(w.tick).arg(w.text, w.goesOn ? QStringLiteral("-") : QString());
        fprintf(stderr, "     %s\n", qPrintable(sung));
        check(s.singer == 0 && s.words.size() == 7 && s.words[0].text == QStringLiteral("Ci") && s.words[0].goesOn && s.words[3].text == QStringLiteral("are") && s.words[4].text == QStringLiteral("burning tonight"), "a syllable for each note, and the last note takes the rest");
        check(s.words[5].tick == 2 * TICKS_PER_BAR - PPQ / 4 && s.words[6].text == QStringLiteral("on") && s.words[6].until == 2 * TICKS_PER_BAR - PPQ / 4 + 4 * PPQ, "a last syllable is held over the notes that are left");
        pat->notes.clear();
        for (int i = 0; i < 32; ++i) note(i * PPQ / 2, PPQ / 2);
        p.lyrics[2].tick += 9;
        const Score even = read(p, { track }, 0, 4, o);
        check(even.words.size() == 10 && even.words[8].text == QStringLiteral("Hold") && even.words[8].tick == 2 * TICKS_PER_BAR && even.words[7].until == 2 * TICKS_PER_BAR - PPQ / 2, "a line begins on the nearest note, and does not take the last one of the line before");
        Engraver with, without;
        with.lay(s, {});
        Score plain = s;
        plain.words.clear();
        without.lay(plain, {});
        check(with.pages() >= 1 && with.spotOf(0).bottom >= without.spotOf(0).bottom && with.spotOf(PPQ).x > with.spotOf(0).x, "they have their place on the paper");
        QTemporaryDir folder;
        const QString file = folder.filePath(QStringLiteral("words.musicxml"));
        QString error;
        check(writeXml(file, s, QStringLiteral("Words"), {}, &error), "a score with words is written");
        QFile f(file);
        const QString xml = f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).simplified() : QString();
        check(xml.count(QStringLiteral("<lyric>")) == 7 && xml.contains(QStringLiteral("<syllabic>begin</syllabic> <text>Ci</text>")) && xml.contains(QStringLiteral("<syllabic>end</syllabic> <text>ty</text>")) && xml.contains(QStringLiteral("<text>on</text> <extend/>")), "with its syllables, in MusicXML");
        o.words = 0;
        check(read(p, { track }, 0, 4, o).words.empty(), "words that are not asked for are not there");
    }
    // Lengths as they are counted
    {
        const std::vector<bool> none(4, false);
        const auto adds = [&](int from, int to, bool rest, const std::vector<bool>& t) {
            int at = from;
            for (const auto& p : split(from, to, rest, t)) { if (p.tick != at) return false; at += p.value.ticks(); }
            return at == to;
        };
        bool all = true;
        for (int from = 0; from < TICKS_PER_BAR; from += 12) for (int to = from + 12; to <= TICKS_PER_BAR; to += 12) all &= adds(from, to, false, none) && adds(from, to, true, none);
        check(all, "any length is written with values that add up");
        const auto whole = split(0, 384, false, none), off = split(48, 144, false, none), across = split(144, 240, false, none);
        check(whole.size() == 1 && whole[0].value == Value { 1, 0, false }, "a whole note");
        check(off.size() == 1 && off[0].value == Value { 4, 0, false }, "an off-beat quarter stays one note");
        const TimeSignature waltz { 3, 4 }, sway { 6, 8 };
        const auto half = split(0, 192, false, none, waltz), silence = split(0, 288, true, none, waltz), two = split(0, 288, false, none, sway), dotted = split(144, 288, false, none, sway);
        check(half.size() == 1 && silence.size() == 1 && silence[0].fullBar == 288, "3/4: a half note, a bar of rest");
        check(two.size() == 1 && two[0].value == Value { 2, 1, false } && dotted.size() == 1 && dotted[0].value == Value { 4, 1, false }, "6/8: two beats of three eighths");
        check(across.size() == 2 && across[0].value == Value { 8, 0, false }, "over the middle of the bar: tied, so that it can be counted");
    }

    const auto fresh = [&](std::vector<Note> notes, int bars) {
        a.newProject(QStringLiteral("halfstar.basic"));
        Project& p = a.project();
        int track, clip;
        {
            auto g = p.lock();
            p.clips.clear(); p.patterns.clear(); p.tracks.erase(std::remove_if(p.tracks.begin(), p.tracks.end(), [](const Track& t) { return t.isInstrument(); }), p.tracks.end());
            p.loopStart = 0; p.loopEnd = bars * TICKS_PER_BAR; p.scaleRoot = 0; p.scale = ScaleType::Major;
            track = p.addTrack(TrackKind::Instrument, InstrumentType::Synth, QStringLiteral("Piano")).id;
            clip = p.addNoteClip(track, 0, bars * TICKS_PER_BAR, bars * TICKS_PER_BAR).id;
            p.pattern(p.clip(clip)->patternId)->notes = std::move(notes);
        }
        a.notifyChanged(true);
        a.selectTrack(track);
        a.commit(QStringLiteral("test"));
        return std::pair { track, clip };
    };
    const auto note = [](int start, int length, int key, float v = 0.8f) { Note n; n.start = start; n.length = length; n.key = key; n.velocity = v; return n; };

    // The first voice fills its bar; the second one has no rests of its own, but never overlaps itself
    const auto fills = [](const Bar& bar, int number, int length = TICKS_PER_BAR) {
        const int begin = number * length, end = begin + length;
        int at = begin;
        for (const auto& e : bar.voices[0].events) { if (e.tick != at) return false; at = e.end(); }
        if (at != end) return false;
        at = begin;
        for (const auto& e : bar.voices[1].events) { if (e.tick < at) return false; at = e.end(); }
        return at <= end;
    };
    // From a track to a score
    {
        const auto [track, clip] = fresh({ note(0, 32, 72), note(32, 32, 74), note(64, 32, 76), note(96, 288, 77), note(384, 96, 60), note(384, 96, 64), note(384, 96, 67), note(480, 384, 78), note(960, 192, 72), note(960, 48, 65), note(1008, 48, 67) }, 4);
        auto g = a.project().lock();
        Options o;
        o.staves = StaffChoice::Treble;
        const Score s = read(a.project(), { track }, 0, 4, o);
        check(s.bars == 4 && s.parts.size() == 1 && s.parts[0].staves.size() == 1, "one part, one staff, four bars");
        const auto& bars = s.parts[0].staves[0].bars;
        const auto& first = bars[0].voices[0].events;
        check(first.size() == 4 && first[0].value.triplet && first[2].value.triplet && first[3].value == Value { 2, 1, false }, "a triplet, then a dotted half");
        check(bars[1].voices[0].events[0].heads.size() == 3, "a chord");
        bool sharp = false, tied = false;
        for (const auto& e : bars[1].voices[0].events) for (const auto& h : e.heads) if (h.key == 78) { sharp |= h.accidental == Accidental::Sharp; tied |= h.tieOut; }
        check(sharp && tied, "a sharp that is not in the key, tied over the bar line");
        check(!bars[2].voices[1].events.empty(), "notes of other lengths together: two voices");
        check(bars[3].voices[0].events.size() == 1 && bars[3].voices[0].events[0].fullBar, "an empty bar has one rest");
        // Each voice fills its bar
        bool full = true;
        for (size_t b = 0; b < bars.size(); ++b)
            full &= fills(bars[b], int(b));
        check(full, "every voice fills its bars, no more and no less");
    }
    // Any notes at all: the bars stay full, pages are laid out, and MusicXML gives the notes back
    {
        unsigned seed = 7;
        const auto random = [&](int n) { seed = seed * 1664525u + 1013904223u; return int((seed >> 8) % unsigned(n)); };
        bool full = true, back = true;
        const QString file = QDir::temp().filePath(QStringLiteral("halfstar-selftest.musicxml"));
        for (int round = 0; round < 120; ++round) {
            static const TimeSignature meters[] = { { 4, 4 }, { 3, 4 }, { 6, 8 }, { 7, 8 }, { 5, 4 }, { 12, 8 }, { 2, 4 }, { 5, 8 } };
            const TimeSignature meter = round < 60 ? meters[0] : meters[round / 2 % 8];
            std::vector<Note> notes;
            const bool played = round % 2;       // as played, off the grid
            for (int i = 0; i < 40; ++i) {
                const int start = played ? random(4 * 384) : random(64) * 24;
                notes.push_back(note(start, std::min(4 * 384 - start, played ? 5 + random(400) : (1 + random(12)) * 24), 36 + random(60)));
            }
            NoteTrack t { QStringLiteral("Any"), notes };
            const Score s = fromNotes({ t }, 100, meter);
            for (const auto& staff : s.parts[0].staves)
                for (size_t b = 0; b < staff.bars.size(); ++b)
                    full &= fills(staff.bars[b], int(b), meter.barTicks());
            Engraver e;
            e.lay(s, { QStringLiteral("Any"), {}, {} });
            QString error;
            std::vector<NoteTrack> read;
            double bpm = 0;
            TimeSignature counted { 0, 0 };
            back &= writeXml(file, s, QStringLiteral("A & B"), {}, &error) && readXml(file, read, &bpm, &error, &counted) && read.size() == 1 && bpm == 100 && counted == meter;
            // What was written, heads joined by ties
            std::multiset<std::pair<int, int>> written, got;
            for (const auto& staff : s.parts[0].staves) for (const auto& b : staff.bars) for (const auto& v : b.voices) for (const auto& ev : v.events) for (const auto& h : ev.heads) if (!h.tieIn) written.insert({ ev.tick, h.key });
            if (!read.empty()) for (const Note& n : read[0].notes) got.insert({ n.start, n.key });
            back &= written == got;
        }
        QFile::remove(file);
        check(full, "random notes: the bars are full");
        check(back, "MusicXML gives the same notes back");
    }
    // Many tracks: smaller staves, and nothing outside of the sheet
    {
        std::vector<NoteTrack> tracks;
        for (int i = 0; i < 24; ++i) tracks.push_back({ QStringLiteral("Track %1").arg(i + 1), { note(0, 96, 40 + i * 2), note(480, 192, 45 + i * 2), note(384 * 5, 96, 70) } });
        Engraver e;
        e.lay(fromNotes(tracks, 120), { QStringLiteral("Many"), {}, {} });
        bool inside = e.pages() > 0;
        size_t heads = 0;
        for (int i = 0; i < e.pages(); ++i) for (const auto* h : e.headsIn(i, QRectF(-1e4, -1e4, 2e4, 2e4))) { inside &= QRectF(0, 0, e.pageWidth(), e.pageHeight()).contains(h->box); ++heads; }
        check(inside && heads >= 72, "a full score of 24 tracks stays on its sheets");
        // A long song is laid out while the mouse moves
        for (auto& t : tracks) for (int i = 0; i < 100 * 8; ++i) t.notes.push_back(note(i * 48, 48, 50 + i % 24));
        QElapsedTimer clock;
        clock.start();
        const Score s = fromNotes(tracks, 120);
        const double reading = double(clock.nsecsElapsed()) / 1e6;
        e.lay(s, { QStringLiteral("Long"), {}, {} });
        fprintf(stderr, "     100 bars of 24 tracks: %.0f ms to read, %.0f ms in all\n", reading, double(clock.nsecsElapsed()) / 1e6);
        check(clock.elapsed() < 1500, "a long song is laid out quickly");
    }
    // Signs, harmony, sections: read from the project, written to MusicXML; compressed files are read too
    {
        auto n = std::vector<Note> { note(0, 96, 58), note(0, 96, 62), note(0, 96, 65), note(384, 96, 57), note(480, 96, 60), note(576, 96, 64), note(672, 96, 67) };
        n[0].marks = Note::Staccato | Note::Accent;
        n[3].marks = Note::Tenuto;
        n[4].slide = true;
        const auto [track, clip] = fresh(n, 2);
        Score s;
        {
            auto g = a.project().lock();
            a.project().scaleRoot = 5;
            a.project().markers = { { 384, QStringLiteral("Chorus <1>") } };
            Options o;
            o.chords = true;
            s = read(a.project(), { track }, 0, 2, o);
        }
        check(s.chords.size() == 2 && s.chords[0].text == QStringLiteral("B\u266d") && s.chords[1].text == QStringLiteral("Am7") && s.chords[1].tick == 384, "chords by their name in the key, also when they are played note by note");
        check(s.sections.size() == 1 && s.sections[0].tick == 384, "sections of the song");
        Engraver e;
        e.lay(s, {}, Engraver::Names::Syllables);
        check(e.pages() == 1, "all of it on paper");
        QTemporaryDir dir;
        QDir(dir.path()).mkpath(QStringLiteral("in/META-INF"));
        QString error;
        std::vector<NoteTrack> back;
        double bpm = 0;
        const QString plain = dir.filePath(QStringLiteral("in/any.xml")), packed = dir.filePath(QStringLiteral("any.mxl"));
        bool ok = writeXml(plain, s, {}, {}, &error);
        { QFile f(plain); f.open(QIODevice::ReadOnly); const QByteArray text = f.readAll(); ok &= text.contains("<rehearsal>Chorus &lt;1&gt;</rehearsal>") && text.contains("<root-alter>-1</root-alter>") && text.contains("minor-seventh"); }
        { QFile f(dir.filePath(QStringLiteral("in/META-INF/container.xml"))); f.open(QIODevice::WriteOnly); f.write("<container><rootfiles><rootfile full-path=\"any.xml\"/></rootfiles></container>"); }
        check(ok && archive::create(dir.filePath(QStringLiteral("in")), QString(), packed, &error) && readXml(packed, back, &bpm, &error) && back.size() == 1 && back[0].notes.size() == 7, "a compressed score (.mxl) is read");
        int marks[128] = {};
        if (!back.empty()) for (const Note& x : back[0].notes) marks[x.key] = x.marks;
        check(marks[58] == (Note::Staccato | Note::Accent) && marks[57] == Note::Tenuto && marks[60] == 0, "articulations are kept");
        Project copy;
        { auto g = a.project().lock(); copy.fromJson(a.project().toJson()); }
        check(copy.patterns.size() == 1 && copy.patterns[0].notes[0].marks == n[0].marks && !copy.patterns[0].notes[0].mute && copy.patterns[0].notes[3].marks == Note::Tenuto, "and saved with the project");
    }
    // In one breath, and louder and louder
    {
        std::vector<Note> n;
        const int melody[] = { 67, 69, 71, 72, 74, 76, 77, 79, 77, 76, 74, 72, 71, 69, 67, 65 };
        for (int i = 0; i < 16; ++i) { Note x; x.start = i * 96; x.length = 90; x.key = melody[i]; x.velocity = i < 8 ? 0.35f + 0.06f * float(i) : 0.8f; n.push_back(x); }
        for (int i = 0; i < 6; ++i) if (i != 3) n[size_t(i)].marks = Note::Slur;        // four notes, then three
        for (int i = 8; i < 15; ++i) n[size_t(i)].marks = Note::Slur;                   // over the bar line
        breathe(n);
        check(n[0].length == 99 && n[3].length == 90 && n[4].length == 99, "a note with a slur lasts until the next one");
        const auto [track, clip] = fresh(n, 4);
        Score s;
        { auto g = a.project().lock(); s = read(a.project(), { track }, 0, 4, {}); }
        const Staff& staff = s.parts[0].staves[0];
        const auto is = [&](size_t i, int from, int to) { return staff.slurs.size() > i && staff.slurs[i].from == from && staff.slurs[i].to == to; };
        check(staff.slurs.size() == 3 && is(0, 0, 288) && is(1, 384, 576) && is(2, 768, 1440), "three slurs, from their first note to their last");
        check(staff.swells.size() == 1 && staff.swells[0].from == 0 && staff.swells[0].to == 768 && staff.swells[0].louder && !staff.bars[1].dynamic && staff.bars[2].dynamic == 6, "a hairpin from p to f, and no letters on the way");
        bool even = true;
        for (const Event& e : staff.bars[0].voices[0].events) even &= e.value == Value { 4, 0, false } && !e.heads.front().tieOut;
        check(even, "and still quarter notes");
        Engraver e;
        e.lay(s, {});
        check(e.pages() == 1, "on paper");
        QTemporaryDir dir;
        const QString file = dir.filePath(QStringLiteral("breath.musicxml"));
        QString error;
        double bpm = 0;
        std::vector<NoteTrack> back;
        check(writeXml(file, s, {}, {}, &error) && readXml(file, back, &bpm, &error) && back.size() == 1 && back[0].notes.size() == 16, "written and read again as MusicXML");
        bool same = back.size() == 1 && back[0].notes.size() == 16;
        for (size_t i = 0; same && i < 16; ++i) same &= (back[0].notes[i].marks & Note::Slur) == (n[i].marks & Note::Slur);
        check(same, "with the same slurs");
        // A file from elsewhere: letters and a hairpin, notes that do not say how loud they are
        QFile f(file);
        f.open(QIODevice::ReadOnly);
        QString text = QString::fromUtf8(f.readAll());
        f.close();
        check(text.contains(QLatin1String("<wedge type=\"crescendo\"/>")) && text.contains(QLatin1String("<p/>")) && text.contains(QLatin1String("<f/>")), "hairpins and letters are in the file");
        text.remove(QRegularExpression(QStringLiteral(" dynamics=\"[0-9.]+\"")));
        f.open(QIODevice::WriteOnly);
        f.write(text.toUtf8());
        f.close();
        back.clear();
        bool swells = readXml(file, back, &bpm, &error) && back.size() == 1 && back[0].notes.size() == 16;
        for (size_t i = 1; swells && i < 8; ++i) swells &= back[0].notes[i].velocity > back[0].notes[i - 1].velocity + 0.02f;
        check(swells && std::abs(back[0].notes[0].velocity - 0.35f) < 0.01f && std::abs(back[0].notes[12].velocity - 0.8f) < 0.01f, "letters and hairpins are heard, from p to f");
    }
    // The part of a tenor saxophone in B flat: read a ninth higher than it sounds
    {
        const auto [track, clip] = fresh({ note(0, 96, 58), note(96, 96, 60), note(192, 96, 62), note(288, 96, 63) }, 1);     // B flat C D E flat
        { auto g = a.project().lock(); a.project().scaleRoot = 10; a.project().scale = ScaleType::Major; a.project().track(track)->written = 14; }
        Score s;
        Options o;
        o.chords = true;
        { auto g = a.project().lock(); s = read(a.project(), { track }, 0, 1, o); }
        const Part& part = s.parts[0];
        const auto& events = part.staves[0].bars[0].voices[0].events;
        check(part.fifths == 0 && part.staves[0].clef == Clef::Treble && events.size() == 4 && events[0].heads[0].line == 5 && events[3].heads[0].line == 8 && events[3].heads[0].key == 63 && events[0].heads[0].accidental == Accidental::None,
              "B flat major for a tenor saxophone: C major, a ninth higher");
        Engraver e;
        e.lay(s, {}, Engraver::Names::Letters);
        QTemporaryDir dir;
        const QString file = dir.filePath(QStringLiteral("tenor.musicxml"));
        QString error;
        double bpm = 0;
        std::vector<NoteTrack> back;
        bool ok = writeXml(file, s, {}, {}, &error);
        { QFile f(file); f.open(QIODevice::ReadOnly); const QByteArray text = f.readAll(); ok &= text.contains("<chromatic>-2</chromatic>") && text.contains("<diatonic>-1</diatonic>") && text.contains("<octave-change>-1</octave-change>") && text.contains("<fifths>0</fifths>"); }
        check(ok && readXml(file, back, &bpm, &error) && back.size() == 1 && back[0].written == 14 && back[0].notes.size() == 4 && back[0].notes[0].key == 58 && back[0].notes[3].key == 63, "in MusicXML too, and heard at its place again");
        Project copy;
        { auto g = a.project().lock(); copy.fromJson(a.project().toJson()); }
        check(copy.track(track) && copy.track(track)->written == 14, "saved with the project");
        for (const Reader& r : readers()) {     // every one of them, there and back
            { auto g = a.project().lock(); a.project().track(track)->written = r.written; s = read(a.project(), { track }, 0, 1, {}); }
            back.clear();
            ok &= writeXml(file, s, {}, {}, &error) && readXml(file, back, &bpm, &error) && back.size() == 1 && back[0].written == r.written && back[0].notes.size() == 4 && back[0].notes[0].key == 58 && back[0].notes[3].key == 63;
        }
        check(ok, "every instrument, there and back");
    }
    // The editor
    {
        const auto [track, clip] = fresh({}, 4);
        Project& p = a.project();
        QQuickWindow window;
        ScoreView view(window.contentItem());
        view.setAllTracks(false);
        view.setWholeSong(false);
        view.setSmallest(1);
        view.setStaves(int(StaffChoice::Treble));
        view.setSize(QSizeF(1200, 800));
        const int clipId = clip;
        const auto notes = [&]() -> std::vector<Note>& { return p.pattern(p.clip(clipId)->patternId)->notes; };
        const auto send = [&](QEvent::Type type, QPointF at, Qt::MouseButton button, Qt::KeyboardModifiers mods) {
            QMouseEvent e(type, at, at, at, button, type == QEvent::MouseButtonRelease ? Qt::NoButton : type == QEvent::MouseMove ? Qt::LeftButton : button, mods);
            QCoreApplication::sendEvent(&view, &e);
        };
        const auto drag = [&](QPointF from, QPointF to, Qt::KeyboardModifiers mods = Qt::NoModifier) {
            send(QEvent::MouseButtonPress, from, Qt::LeftButton, mods);
            for (int i = 1; i <= 4; ++i) send(QEvent::MouseMove, from + (to - from) * i / 4.0, Qt::NoButton, mods);
            send(QEvent::MouseButtonRelease, to, Qt::LeftButton, mods);
        };
        const auto key = [&](int k, Qt::KeyboardModifiers mods = Qt::NoModifier) { QKeyEvent e(QEvent::KeyPress, k, mods); QCoreApplication::sendEvent(&view, &e); };
        // Where a line of the staff is, at a time
        const auto place = [&](int tick, int line) {
            Engraver::Place pl;
            pl.valid = true;
            pl.bar = tick / TICKS_PER_BAR;
            pl.tick = tick;
            pl.line = line;
            for (int s = 0; s < 40; ++s) {       // the system that holds this bar
                const auto spot = view.engraver().spotOf(tick);
                if (view.engraver().pageOf(s) == spot.page && std::abs(view.engraver().staffTop(s, 0, 0) - spot.top) < 8) { pl.system = s; break; }
            }
            const auto spot = view.engraver().spotOf(tick);
            return view.contentOf(spot.page, view.engraver().pointOf(pl)) - QPointF(view.scrollX, view.scrollY);
        };
        const auto click = [&](QPointF at, Qt::KeyboardModifiers mods = Qt::NoModifier) { drag(at, at, mods); };

        view.setDuration(4);
        click(place(0, 0));
        check(notes().size() == 1 && notes()[0].key == 64 && notes()[0].start == 0 && notes()[0].length == 96, "a click on the lowest line writes an E, a quarter long");
        click(place(96, 2));
        check(notes().size() == 2 && notes()[1].key == 67 && notes()[1].start == 96, "then a G on the next beat");
        click(place(0, 4));
        check(notes().size() == 3 && notes()[2].key == 71 && notes()[2].start == 0 && notes()[2].length == 96, "above a note: a chord");
        view.setAccidental(1);
        click(place(192, 1));
        check(notes().size() == 4 && notes()[3].key == 66 && view.accidental() == 0, "a sharp, for one note");
        a.undo();
        check(notes().size() == 3, "undo takes the last note away");
        a.redo();
        drag(place(96, 2), place(96, 3));
        check(notes()[1].key == 69 && notes()[1].start == 96, "dragged up a line: A");
        drag(place(96, 3), place(288, 3));
        check(notes()[1].key == 69 && notes()[1].start == 288, "dragged to another beat");
        view.setDuration(8);
        check(notes()[1].length == 48, "another length for the selected note");
        view.setLoudness(0.35);
        check(std::abs(notes()[1].velocity - 0.35f) < 0.001f, "and another loudness");
        const size_t before = notes().size();
        send(QEvent::MouseButtonPress, place(288, 3), Qt::RightButton, Qt::NoModifier);
        send(QEvent::MouseButtonRelease, place(288, 3), Qt::RightButton, Qt::NoModifier);
        check(notes().size() == before - 1, "a right click deletes a note");
        view.setSize(QSizeF(1200, 799));
        check(view.contentSize().height() > 800, "sheets are longer than the window");

        // Written for a clarinet: a click on the E line is heard as a D
        a.selectTrack(track);
        view.setWritten(2);
        {
            const auto was = notes();
            view.setAccidental(0);
            click(place(576, 0));
            check(notes().size() == was.size() + 1 && notes().back().key == 62, "for a clarinet, the line of the E is a D");
            view.setWritten(0);
        }
        // The keyboard
        key(Qt::Key_A, Qt::ControlModifier);
        key(Qt::Key_Delete);
        check(notes().empty(), "all deleted");
        view.setKeyboard(true);
        for (int i = 0; i < 40; ++i) key(Qt::Key_Left);
        key(Qt::Key_3);
        key(Qt::Key_G); key(Qt::Key_A); key(Qt::Key_R); key(Qt::Key_B); key(Qt::Key_4); key(Qt::Key_C); key(Qt::Key_E, Qt::ShiftModifier);
        std::vector<std::tuple<int, int, int>> got;
        for (const Note& n : notes()) got.push_back({ n.start, n.length, n.key });
        check(got == std::vector<std::tuple<int, int, int>> { { 0, 96, 67 }, { 96, 96, 69 }, { 288, 96, 71 }, { 384, 48, 72 }, { 384, 48, 76 } }, "G A rest B, then C and E in a chord, with the letters");
        key(Qt::Key_Backspace);
        check(notes().size() == 3, "Backspace takes the last chord away");
        emit a.notePlayed(track, 61, 0.5f);
        emit a.notePlayed(track, 65, 0.5f);
        check(notes().size() == 5 && notes()[3].start == 384 && notes()[4].start == 384 && notes()[4].length == 48, "a chord on a MIDI keyboard");
        key(Qt::Key_Backspace);
        key(Qt::Key_Escape);
        emit a.notePlayed(track, 61, 0.5f);
        check(!view.keyboard() && notes().size() == 3, "and only while writing with the keyboard");
        // A slur over the notes that are selected, and off again; then louder and louder
        key(Qt::Key_A, Qt::ControlModifier);
        {
            const auto was = notes();
            key(Qt::Key_S);
            const auto now = notes();
            check(now[0].marks == Note::Slur && now[1].marks == Note::Slur && now[2].marks == 0 && now[0].length == 99 && view.marks() == Note::Slur, "S: in one breath, the last note ends it");
            key(Qt::Key_S);
            check(notes()[0].marks == 0 && notes()[1].marks == 0 && notes()[0].length == 96, "S again: each on its own");
            view.swell(1);
            check(notes()[0].velocity < notes()[1].velocity && notes()[1].velocity < notes()[2].velocity && notes()[2].velocity > notes()[0].velocity + 0.25f, "louder and louder");
            while (notes() != was) { const auto before2 = notes(); a.undo(); if (notes() == before2) break; }
            check(notes() == was, "and back");
        }
        // Copies go to the next beats, and only as far as there is room
        key(Qt::Key_A, Qt::ControlModifier);
        key(Qt::Key_D, Qt::ControlModifier);
        check(notes().size() == 6 && notes()[3].start == 384 && notes()[5].start == 672, "Ctrl+D repeats");
        key(Qt::Key_Up);
        check(notes()[3].key == 68, "the arrows move by semitones");

        key(Qt::Key_A, Qt::ControlModifier);
        view.toggleMark(Note::Accent);
        const bool all = std::all_of(notes().begin(), notes().end(), [](const Note& n) { return n.marks == Note::Accent; }) && view.marks() == Note::Accent;
        view.toggleMark(Note::Accent);
        check(all && view.marks() == 0 && notes()[0].marks == 0, "accents, on and off");

        // Keys: lines follow the signature
        view.setScale(2, int(ScaleType::Major));
        key(Qt::Key_A, Qt::ControlModifier);
        key(Qt::Key_Delete);
        view.setDuration(4);
        click(place(0, 1));
        check(notes().size() == 1 && notes()[0].key == 66, "in D, the F line is an F sharp");
        // Outside of the clips
        view.setWholeSong(true);
        { auto g = p.lock(); p.clip(clipId)->length = TICKS_PER_BAR; p.loopEnd = TICKS_PER_BAR; }
        a.notifyChanged(false);
        const size_t clips = p.clips.size();
        click(place(2 * TICKS_PER_BAR, 4));
        check(p.clips.size() == clips + 1 && p.clips.back().start == 2 * TICKS_PER_BAR && p.clips.back().track == track, "where there is no clip, one is made");
        view.setWholeSong(false);

        // On paper
        QString error;
        const QString pdf = QDir::temp().filePath(QStringLiteral("halfstar-selftest.pdf"));
        check(view.exportPdf(pdf, &error) && QFile(pdf).size() > 2000, "saved as PDF");
        if (!qEnvironmentVariableIsSet("HALFSTAR_KEEP")) QFile::remove(pdf);
    }
    // Signs of every kind together, to be looked at as well
    {
        std::vector<Note> n;
        const auto put = [&](int at, int length, std::initializer_list<int> keys, float v = 0.6f) { for (int k : keys) n.push_back(note(at, length, k, v)); };
        put(0, 96, { 63, 67, 70 }); put(96, 96, { 62, 65, 68, 71 }); put(192, 24, { 75 }); put(216, 24, { 76 }); put(240, 24, { 77 }); put(264, 24, { 78 }); put(288, 72, { 79 }); put(360, 24, { 80 });
        put(384, 32, { 82 }); put(416, 32, { 80 }); put(448, 32, { 79 }); put(480, 96, { 60, 61, 62, 63 }, 0.3f); put(576, 384, { 84 }, 0.3f); put(576, 96, { 63 }, 0.3f); put(672, 48, { 65 }, 0.3f); put(720, 48, { 66 }, 0.3f);
        put(768, 192, { 58, 74 }, 0.9f); put(960, 12, { 90 }, 0.9f); put(972, 12, { 91 }, 0.9f); put(984, 24, { 87 }, 0.9f); put(1008, 48, { 55 }, 0.9f); put(1104, 48, { 96 }, 0.9f);
        n[3].marks = Note::Staccato; n[7].marks = Note::Accent; n[8].marks = Note::Staccato; n[9].marks = Note::Staccato | Note::Accent; n[10].marks = Note::Tenuto; n[13].slide = n[14].slide = true;
        put(1152, 48, { 40, 47, 52, 63 }); put(1200, 96, { 40, 47, 52, 66 }); put(1296, 48, { 70 }); put(1344, 192, { 36, 48, 72, 76, 79 });
        fresh(n, 4);
        QQuickWindow window;
        ScoreView view(window.contentItem());
        view.setSmallest(2);
        { auto g = a.project().lock(); a.project().markers = { { 0, QStringLiteral("Intro") }, { 768, QStringLiteral("Verse 1") } }; }
        view.show(true, true, Engraver::Names::Letters);
        view.setScale(3, int(ScaleType::Major));
        for (const auto staves : { StaffChoice::Treble, StaffChoice::Grand }) {
            view.setStaves(int(staves));
            const QString pdf = QDir::temp().filePath(QStringLiteral("halfstar-selftest-signs%1.pdf").arg(int(staves)));
            check(view.exportPdf(pdf, nullptr), "many signs on a page");
            if (!qEnvironmentVariableIsSet("HALFSTAR_KEEP")) QFile::remove(pdf);
        }
        view.setSmallest(1);
        view.show(false, true, Engraver::Names::None);
    }
    // A full score, to be looked at (HALFSTAR_KEEP=1 keeps the file)
    {
        a.newProject(QStringLiteral("halfstar.trap"));
        QQuickWindow window;
        ScoreView view(window.contentItem());
        view.setSize(QSizeF(1200, 800));
        view.setAllTracks(true);
        QString error;
        const QString pdf = QDir::temp().filePath(QStringLiteral("halfstar-selftest-full.pdf"));
        check(view.engraver().score().parts.size() > 1 && view.exportPdf(pdf, &error), "a full score as PDF");
        view.setAllTracks(false);
        if (!qEnvironmentVariableIsSet("HALFSTAR_KEEP")) QFile::remove(pdf);
    }
    fprintf(stderr, failures ? "SELFTEST FAILED\n" : "SELFTEST OK\n");
    return failures;
}

} // namespace halfstar
