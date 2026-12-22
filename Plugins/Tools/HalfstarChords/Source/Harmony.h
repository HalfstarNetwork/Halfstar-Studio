// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#pragma once
// Chords: their names, those of a key, what follows well, and how they are played. Nothing about the
// project or the interface here.
#include "core/Project.h"

#include <vector>

namespace halfstar::harmony {

struct Chord {
    int root = 0;               // 0 = C ... 11 = B
    QString type;               // "", "m", "maj7", "sus4"... as noteedits::chordName() writes them
    int bass = -1;              // another note below, -1: the root
    bool operator==(const Chord&) const = default;
    QString name(bool flats = false) const;
    std::vector<int> steps() const;         // above the root: 0, 4, 7
};
// "F#m7/C#"; false when it is not one that is known
bool parse(const QString& name, Chord* out);

enum class Kind { Triad, Seventh, Ninth, Sus2, Sus4, Count };       // how rich the chords are
QString kindName(Kind k);

// A chord to choose, in a key
struct Option {
    Chord chord;
    QString degree;             // "ii", "V", "bVII"
    bool inKey = true;          // or a colour, that comes from elsewhere
    int follows = 0;            // how well it comes after the chord before: 0 to 3
};
// Without a scale, the major one. before: nullptr at the beginning
std::vector<Option> options(int root, ScaleType scale, Kind kind, const Chord* before);
QString degreeOf(const Chord& c, int root, ScaleType scale);     // empty when it has none
bool isMajor(ScaleType s);
bool writtenWithFlats(int root, ScaleType scale);

struct Progression { QString mood; bool major; std::vector<Chord> chords; };     // from C, one for each bar
const std::vector<Progression>& progressions();

// --- Playing them ---
enum class Voicing { Smooth, Root, Open, Wide, Count };
QString voicingName(Voicing v);
// The keys that are played. before: those of the chord before, for Smooth. centre: about where, 60 is middle C
std::vector<int> voice(const Chord& c, Voicing v, const std::vector<int>& before, int centre);
int bassKey(const Chord& c);            // for the left hand

int rhythmCount();
QString rhythmName(int rhythm);
// Notes from `start` to `end`, in ticks of a pattern whose bars begin at multiples of barTicks. bass: -1 none
std::vector<Note> play(const std::vector<int>& keys, int bass, int rhythm, int start, int end, int barTicks);

} // namespace halfstar::harmony
