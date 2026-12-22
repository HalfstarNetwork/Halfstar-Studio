// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#pragma once
// From the notes of tracks to written music: rhythm as it is counted, voices, rests, ties, names of
// the notes in the key, accidentals and beams. Nothing about places on the paper here (Engraver.h).
#include "core/Project.h"

#include <array>
#include <optional>
#include <vector>

namespace halfstar::score {

enum class Clef { Treble, Bass, TrebleUp, BassDown, Percussion };       // Up, Down: written an octave from the sound
enum class StaffChoice { Auto, Treble, Bass, Grand };

struct Options {
    int smallest = TICKS_PER_STEP;      // shortest value written: 48, 24 or 12 ticks
    StaffChoice staves = StaffChoice::Auto;
    bool chords = false;                // their names above the music
    bool sections = true;               // the markers of the Arrangement, above it too
    int words = 0;                      // the track that sings the lyrics of the project, 0: they are not written
};

// The note of the project behind a head: a place in the pattern of a clip
struct Source {
    int clip = 0, index = -1;
    bool operator==(const Source&) const = default;
    auto operator<=>(const Source&) const = default;
};

enum class Accidental { None, Sharp, Flat, Natural, DoubleSharp, DoubleFlat };

struct Head {
    int key = 60;
    int line = 0;           // half spaces above the bottom line of the staff
    Accidental accidental = Accidental::None;   // to be written
    bool cross = false;     // percussion: x instead of a round head
    bool tieIn = false, tieOut = false;
    float velocity = 0.8f;
    int roll = 1;
    int marks = 0;          // Note::Mark
    bool slide = false;     // glides from the note before
    Source source;
    int track = 0;
};

// 1 whole, 2 half, 4 quarter... 32
struct Value {
    int base = 4, dots = 0;
    bool triplet = false;
    int ticks() const { const int t = 4 * PPQ / base; const int d = dots ? t * 3 / 2 : t; return triplet ? d * 2 / 3 : d; }
    bool operator==(const Value&) const = default;
};

struct Event {
    int tick = 0;           // from the start of the score
    Value value;
    int fullBar = 0;        // ticks of the bar: a rest for the whole bar, written in its middle
    std::vector<Head> heads;    // from the lowest to the highest; empty: a rest
    int beam = -1;          // events of a voice under the same beam share a number
    bool rest() const { return heads.empty(); }
    int end() const { return tick + (fullBar ? fullBar : value.ticks()); }
};

struct Voice { std::vector<Event> events; int stems = 0; };     // stems: 1 up, -1 down, 0 as each chord likes
struct Bar { std::array<Voice, 2> voices; int dynamic = 0; };   // dynamic: 0 none, 1 ppp ... 8 fff, written under the bar
// Notes in one breath: from the first of them to the last, by the ticks where they begin
struct Slur { int from = 0, to = 0; Source first, last; };
struct Swell { int from = 0, to = 0; bool louder = true; };     // a hairpin
struct Staff { Clef clef = Clef::Treble; std::vector<Bar> bars; std::vector<Slur> slurs {}; std::vector<Swell> swells {}; };
// written: semitones between what is heard and what is written, for a clarinet or a saxophone.
// fifths: the key signature on its staves
struct Part { int track = 0; QString name; std::vector<Staff> staves; int written = 0; int fifths = 0; };

struct Label { int tick; QString text; };
// What is sung on a note. until: where the last note on the same syllable begins
struct Word { int tick = 0; QString text; bool goesOn = false; int until = 0; };

struct Score {
    int start = 0;          // tick of the project where it begins
    int bars = 0;
    int fifths = 0;         // key signature of the song: sharps when positive, flats when negative
    double bpm = 120;
    TimeSignature meter;
    int barTicks() const { return meter.barTicks(); }
    bool swing = false;
    std::vector<Part> parts;
    std::vector<Label> chords, sections;
    int singer = -1;        // the part whose first staff has the words under it
    std::vector<Word> words;
};

// What tracks play between two bars. The project is locked by the caller
Score read(const Project& p, const std::vector<int>& tracks, int start, int bars, const Options& options);

int keySignature(int root, ScaleType scale);
// Instruments that do not play the note they read
struct Reader { const char* name; int written; };
const std::vector<Reader>& readers();       // the first one reads what is heard
// Values that add up to a length, as a musician would count them from this place in the bar.
// triplet(beat): this beat of the bar is counted in three. fullBar: a rest that fills its bar
struct Piece { int tick; Value value; int fullBar = 0; };
std::vector<Piece> split(int from, int to, bool rest, const std::vector<bool>& tripletBeats, const TimeSignature& meter = {});

// Notes with a slur last until the next one begins, and a hair more: an instrument that glides or
// plays legato hears that they are tied
void breathe(std::vector<Note>& notes);

// Name of a sound in a key. diatonic: 7 per octave, 35 is middle C; alter: -2..2 semitones
struct Spelling { int diatonic, alter; };
Spelling spell(int key, int fifths);
int alterOf(int diatonic, int fifths);      // what the key signature does to a line
int soundOf(int diatonic, int alter);       // MIDI key

int bottomLine(Clef c);                     // diatonic number of the lowest line, as it sounds
// Percussion: where a drum is written, by its role ("kick", "snare"...)
struct DrumPlace { int line; bool cross; };
DrumPlace drumPlace(const QString& role, int fallback);
bool isPercussion(const Track& t);
QString drumRole(const Track& t, int key);

} // namespace halfstar::score
