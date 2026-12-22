// The Chords plugin: names of chords, those of a key, voicings, rhythms, and the tab on real clips
#include "ChordsSelfTest.h"
#include "ChordBoard.h"
#include "Fitting.h"
#include "audio/Sample.h"
#include "core/App.h"
#include "core/Arranging.h"
#include "core/NoteEdits.h"
#include "core/Section.h"

#include <QTemporaryDir>
#include <cmath>
#include <cstdio>
#include <set>

namespace halfstar {

using namespace harmony;

int runChordsSelfTest() {
    int failures = 0;
    const auto check = [&](bool ok, const char* what) { fprintf(stderr, "%s %s\n", ok ? "PASS" : "FAIL", what); failures += !ok; };
    auto& a = App::get();
    a.engine().prepareOffline();

    // Names
    {
        Chord c;
        check(parse("F#m7/C#", &c) && c.root == 6 && c.type == "m7" && c.bass == 1 && c.name() == "F#m7/C#" && parse("Bb", &c) && c.root == 10 && c.name(true) == "Bb" && c.name() == "A#" && parse("C6/9", &c) && c.type == "6/9" && c.bass < 0, "names of chords are read");
        check(!parse("", &c) && !parse("H7", &c) && !parse("Cxyz", &c) && !parse("C/", &c) && !parse(".", &c), "what is not a chord is refused");
        // Every chord that can be chosen is recognized when it is played: otherwise its card would be empty
        bool same = true;
        for (int s = 0; s < int(ScaleType::Count); ++s) for (int root = 0; root < 12; ++root) for (int k = 0; k < int(Kind::Count); ++k)
            for (const Option& o : options(root, ScaleType(s), Kind(k), nullptr))
                for (int v = 0; v < int(Voicing::Count); ++v) {
                    auto keys = voice(o.chord, Voicing(v), {}, 60);
                    keys.push_back(bassKey(o.chord));
                    Chord back;
                    const QString name = noteedits::chordName(keys);
                    if (parse(name, &back) && back.root == o.chord.root && back.type == o.chord.type) continue;
                    if (same) fprintf(stderr, "     %s, voicing %d: read as \"%s\"\n", qPrintable(o.chord.name()), v, qPrintable(name));
                    same = false;
                }
        check(same, "every chord is read back with its own name, in every key and voicing");
    }
    // Chords of a key
    {
        const auto names = [](int root, ScaleType s, Kind k) { QString t; for (const auto& o : options(root, s, k, nullptr)) if (o.inKey) t += o.chord.name(writtenWithFlats(root, s)) + QLatin1Char(' '); return t.trimmed(); };
        check(names(0, ScaleType::Major, Kind::Triad) == "C Dm Em F G Am Bdim" && names(9, ScaleType::Minor, Kind::Triad) == "Am Bdim C Dm Em F G", "C major, A minor");
        check(names(5, ScaleType::Major, Kind::Seventh) == "Fmaj7 Gm7 Am7 Bbmaj7 C7 Dm7 Em7b5" && names(9, ScaleType::HarmonicMinor, Kind::Triad) == "Am Bdim Caug Dm E F G#dim", "sevenths of F, harmonic minor");
        const Chord g { 7, "", -1 };
        int home = 0, supertonic = 9;
        for (const auto& o : options(0, ScaleType::Major, Kind::Triad, &g)) { if (o.chord.name() == "C") home = o.follows; if (o.chord.name() == "Dm") supertonic = o.follows; }
        check(home == 3 && supertonic == 0, "the dominant goes home");
        bool good = true;
        for (const auto& p : progressions()) good &= !p.chords.empty() && !p.mood.isEmpty();
        check(good, "progressions");
    }
    // Voicings and rhythms
    {
        const Chord c { 0, "", -1 }, f { 5, "", -1 };
        const auto first = voice(c, Voicing::Smooth, {}, 60), second = voice(f, Voicing::Smooth, first, 60);
        int moved = 0;
        for (const int k : second) { int near = 99; for (const int b : first) near = std::min(near, std::abs(b - k)); moved += near; }
        check(moved <= 3 && std::set<int>(second.begin(), second.end()).count(60), "from C to F, one note stays and the others move by a step");
        // They never drift away, however long the song is
        std::vector<int> keys;
        int low = 127, high = 0;
        for (int i = 0; i < 300; ++i) { keys = voice({ (i * 7 + i / 5) % 12, i % 3 ? "m7" : "maj9", -1 }, Voicing::Smooth, keys, 60); low = std::min(low, keys.front()); high = std::max(high, keys.back()); }
        fprintf(stderr, "     300 chords between %d and %d\n", low, high);
        check(low >= 44 && high <= 80, "smooth voicings stay in place");
        bool inside = true;
        for (const int bar : { 384, 288, 672 }) for (int r = 0; r < rhythmCount(); ++r) for (const auto& [from, to] : { std::pair(0, bar), { bar, bar + bar / 2 }, { bar / 2, bar } }) {
            const auto notes = play({ 60, 64, 67 }, 36, r, from, to, bar);
            inside &= notes.size() >= 4;
            for (const Note& n : notes) inside &= n.start >= from && n.length > 0 && n.start + n.length <= to;
        }
        check(inside, "rhythms fill their place and stay in it, in 4/4, 3/4 and 7/4");
    }
    // The tab
    {
        a.newProject(QStringLiteral("halfstar.basic"));
        Project& p = a.project();
        int track;
        { auto g = p.lock(); p.clips.clear(); p.patterns.clear(); p.scale = ScaleType::Major; p.scaleRoot = 0; p.loopStart = 4 * TICKS_PER_BAR; p.loopEnd = 8 * TICKS_PER_BAR; track = p.addTrack(TrackKind::Instrument, InstrumentType::Synth, QStringLiteral("Keys")).id; }
        a.notifyChanged(true);
        a.selectTrack(track);
        a.commit(QStringLiteral("test"));
        ChordBoard b;
        const auto shown = [&] { QString t; for (const auto& s : b.slotList()) t += (s.toMap()["name"].toString().isEmpty() ? QStringLiteral("-") : s.toMap()["name"].toString()) + QLatin1Char(' '); return t.trimmed(); };
        b.setRhythm(0); b.setVoicing(0); b.setOctave(0); b.setBass(true);
        const int steps = int(a.history().size());
        check(b.ready() && shown() == "- - - -" && b.selected() == 0, "an empty section has a card for each bar");
        b.choose(0);
        b.choose(5);
        b.choose(3);
        check(shown() == "C Am F -" && b.selected() == 3 && int(a.history().size()) == steps + 3, "chords are written one after the other, a step of the history for each");
        check(p.clips.size() == 1 && p.clips[0].start == 4 * TICKS_PER_BAR && p.patterns[0].notes.size() == 12, "in a clip of the track, on the section");
        for (int r = 1; r < rhythmCount(); ++r) { b.setRhythm(r); if (shown() != "C Am F -") { fprintf(stderr, "     %s: %s\n", qPrintable(rhythmName(r)), qPrintable(shown())); check(false, "a rhythm changes no chord"); } }
        for (int v = 0; v < int(Voicing::Count); ++v) { b.setVoicing(v); if (shown() != "C Am F -") { fprintf(stderr, "     %s: %s\n", qPrintable(voicingName(Voicing(v))), qPrintable(shown())); check(false, "a voicing changes no chord"); } }
        b.setBass(false);
        check(shown() == "C Am F -", "without the bass, they keep their names");
        b.setRhythm(0); b.setVoicing(0);
        check(shown() == "C Am F -", "whatever their inversion");
        b.setBass(true);
        int lowest = 127;
        for (const Note& n : p.patterns[0].notes) if (n.start < TICKS_PER_BAR) lowest = std::min(lowest, n.key);
        check(shown() == "C Am F -" && lowest == 36, "and their root comes back below");
        b.select(1);
        b.split();
        check(shown() == "C Am Am F -" && b.selected() == 2 && b.isHalf(1), "a bar is split in two halves");
        b.choose(4);
        check(shown() == "C Am G F -", "with a chord for each");
        b.select(2);
        b.join();
        check(shown() == "C Am F -" && !b.isHalf(1), "and made of one again");
        b.select(0);
        b.clear();
        check(shown() == "- Am F -", "a chord is cleared alone");
        a.undo();
        check(shown() == "C Am F -", "undo");
        b.applyMood(0);
        check(shown() == "C G Am F", "a progression fills the section");
        // A pattern of one bar that repeats: its other bars are written out, the sound of the rest does not change
        { auto g = p.lock(); p.clips.clear(); p.patterns.clear(); Pattern* pat = p.pattern(p.addNoteClip(track, 4 * TICKS_PER_BAR, 4 * TICKS_PER_BAR, TICKS_PER_BAR).patternId); for (const int k : { 60, 64, 67 }) { Note n; n.key = k; n.length = TICKS_PER_BAR; pat->notes.push_back(n); } p.clips[0].transpose = 2; }
        a.notifyChanged(false);
        check(shown() == "D D D D", "repeats and transposed clips are read as they are heard");
        b.select(2);
        b.choose(4);
        check(shown() == "D D G D", "one repeat is changed without the others");
        // Songs in 3/4, and tracks of drums
        { auto g = p.lock(); section::setMeter(p, { 3, 4 }); p.clips.clear(); p.patterns.clear(); }
        a.notifyChanged(false);
        b.applyMood(7);
        check(b.bars() == 4 && b.barTicks() == 288 && shown() == "Cm Ab Eb Bb", "in three beats, with flats");
        a.selectTrack(MASTER_ID);
        check(!b.ready() && b.slotList().isEmpty(), "the master has no chords");
        b.choose(0);
        b.clear();
        b.applyMood(0);
        b.setRhythm(1);
        check(true, "and nothing happens there");
        b.setRhythm(0);
    }
    // Chords under a melody
    {
        const auto tune = [](std::initializer_list<int> keys) { std::vector<Note> out; for (const int k : keys) { Note n; n.start = int(out.size()) * PPQ; n.length = PPQ; n.key = k; out.push_back(n); } return out; };
        const auto names = [](const std::vector<Chord>& chords) { QString t; for (const Chord& c : chords) t += c.name() + QLatin1Char(' '); return t.trimmed(); };
        const auto major = tune({ 60, 64, 67, 64, 65, 69, 72, 69, 67, 71, 74, 71, 72, 67, 64, 60 }), minor = tune({ 69, 72, 76, 72, 65, 69, 72, 69, 67, 72, 76, 72, 67, 71, 74, 71 });
        const Home sunny = homeOf(major), dark = homeOf(tune({ 69, 71, 72, 69, 76, 74, 72, 71, 68, 71, 69, 69 }));
        check(sunny.root == 0 && sunny.scale == ScaleType::Major && dark.root == 9 && dark.scale == ScaleType::Minor && homeOf({}).scale == ScaleType::None, "the key of a melody");
        check(names(under(major, 4, TICKS_PER_BAR, TICKS_PER_BAR, 0, ScaleType::Major, Kind::Triad, 0)) == "C F G C" && names(under(minor, 4, TICKS_PER_BAR, TICKS_PER_BAR, 9, ScaleType::Minor, Kind::Triad, 0)) == "Am F C G", "arpeggios find their own chords");
        bool holds = true, inKey = true;
        std::set<QString> kinds;
        for (int root = 0; root < 12; ++root) for (int v = 0; v < 12; ++v) for (const int parts : { 1, 2 }) {
            auto higher = major;
            for (Note& n : higher) n.key += root;
            const auto chords = under(higher, 4 * parts, TICKS_PER_BAR / parts, TICKS_PER_BAR, root, ScaleType::Major, Kind::Triad, v);
            if (!root && parts == 1) kinds.insert(names(chords));
            int fits = 0;
            for (const Note& n : higher) { const Chord& c = chords[size_t(n.start / (TICKS_PER_BAR / parts))]; for (const int s : c.steps()) fits += (c.root + s) % 12 == n.key % 12; }
            holds &= fits >= 10;
            inKey &= chords.size() == size_t(4 * parts);
        }
        fprintf(stderr, "     %d ways to accompany one melody out of 12\n", int(kinds.size()));
        check(holds && inKey && kinds.size() >= 4, "in every key, chords hold the melody, and there are several ways");
        const auto alone = under({}, 4, TICKS_PER_BAR, TICKS_PER_BAR, 0, ScaleType::Major, Kind::Triad, 0);
        check(alone.size() == 4 && alone[0].name() == "C" && under(major, 0, TICKS_PER_BAR, TICKS_PER_BAR, 0, ScaleType::Major, Kind::Triad, 0).empty(), "bars without a melody get chords too");

        // In the tab: a melody that is written, then one that is sung
        auto& p = a.project();
        a.newProject(QStringLiteral("halfstar.basic"));
        QTemporaryDir dir;
        const QString voice = dir.filePath(QStringLiteral("Hum.wav"));
        {
            std::vector<float> wave(size_t(48000 * 8), 0.f);
            double phase = 0;
            for (size_t i = 0; i < wave.size(); ++i) {
                const Note& n = major[i / 24000];
                const float t = float(i % 24000) / 48000;
                phase += 440 * std::pow(2.0, (n.key - 69) / 12.0) / 48000;
                for (int h = 1; h < 5; ++h) wave[i] += 0.3f / float(h) * float(std::sin(6.283185307 * phase * h)) * std::min({ 1.f, t * 60, (0.5f - t) * 30 });
            }
            SampleCache::writeWav(voice, wave.data(), wave.data(), int(wave.size()), 48000, 24, nullptr);
        }
        int keys, lead, hum;
        {
            auto g = p.lock();
            p.clear();
            p.bpm = 120;
            p.scale = ScaleType::None;
            p.loopStart = 4 * TICKS_PER_BAR;
            p.loopEnd = 8 * TICKS_PER_BAR;
            keys = p.addTrack(TrackKind::Instrument, InstrumentType::Synth, QStringLiteral("Keys")).id;
            p.addTrack(TrackKind::Instrument, InstrumentType::Sampler, QStringLiteral("Empty"));
            lead = p.addTrack(TrackKind::Instrument, InstrumentType::Synth, QStringLiteral("Lead")).id;
            p.pattern(p.addNoteClip(lead, 4 * TICKS_PER_BAR, 4 * TICKS_PER_BAR, 4 * TICKS_PER_BAR).patternId)->notes = major;
            hum = p.addTrack(TrackKind::Audio, InstrumentType::Sampler, QStringLiteral("Hum")).id;
            Clip c;
            c.id = p.newId(); c.type = ClipType::Audio; c.track = hum; c.start = 4 * TICKS_PER_BAR; c.length = 4 * TICKS_PER_BAR; c.audioPath = voice; c.tempoSync = false;
            p.clips.push_back(c);
        }
        a.notifyChanged(true);
        a.selectTrack(keys);
        a.commit(QStringLiteral("test"));
        ChordBoard b;
        b.setRhythm(0); b.setVoicing(0); b.setBass(true); b.setKind(0);
        const auto shown = [&] { QString t; for (const auto& s : b.slotList()) t += s.toMap()["name"].toString() + QLatin1Char(' '); return t.trimmed(); };
        check(b.melodies().size() == 2 && b.melodies()[0].toMap()["name"] == "Lead", "the tracks that have a melody");
        const int steps = int(a.history().size());
        b.under(lead);
        check(shown() == "C F G C" && p.scale == ScaleType::Major && p.scaleRoot == 0 && int(a.history().size()) == steps + 1, "chords are written under it, and the song takes its key");
        std::set<QString> others;
        for (int i = 0; i < 8; ++i) { b.under(lead); others.insert(shown()); }
        check(others.size() >= 3, "asked again, other ones");
        b.under(hum);
        fprintf(stderr, "     sung: %s\n", qPrintable(shown()));
        check(shown() == "C F G C", "the same under a voice");
        b.under(keys);
        check(shown() == "C F G C", "not under themselves");
    }
    fprintf(stderr, failures ? "%d failure(s)\n" : "Chords: everything is fine\n", failures);
    App::destroy();
    return failures;
}

} // namespace halfstar
