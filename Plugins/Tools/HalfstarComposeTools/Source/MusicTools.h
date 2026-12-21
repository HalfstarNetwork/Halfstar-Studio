#pragma once
// Composition helpers: chords, arpeggiator, humanize/quantize and pattern
// generators. All functions are pure: they take and return notes.
#include "core/Project.h"
#include <QStringList>
#include <vector>

namespace halfstar::music {

enum class Chord { Off = 0, Major, Minor, Diminished, Augmented, Sus2, Sus4, Major7, Minor7, Dominant7, Add9, Power,
                   ScaleTriad, ScaleSeventh, Count };
QString chordName(Chord c);
// Keys of the chord built on `root` (scale chords use the project key)
std::vector<int> chordKeys(int root, Chord c, int scaleRoot, ScaleType scale);

enum class ArpMode { Up = 0, Down, UpDown, Random, Count };
QString arpModeName(ArpMode m);
// Turns the given notes (usually chords) into an arpeggio over their time span
std::vector<Note> arpeggiate(const std::vector<Note>& notes, ArpMode mode, int rateTicks, float gate = 0.9f);

// Random velocity and timing variations (amount 0..1), deterministic for a seed
void humanize(std::vector<Note>& notes, float velocityAmount, int timingTicks, unsigned seed);
// Moves note starts toward the grid (strength 0..1)
// length: of the pattern, whose end is its start again (0: no end)
void quantize(std::vector<Note>& notes, int gridTicks, float strength = 1.f, int length = 0);
// Extends each note up to the next one (smooth 808 lines and pads)
void legato(std::vector<Note>& notes);

enum class HatStyle { Trap = 0, Drill, BoomBap, Bounce, RandomRolls, Count };
QString hatStyleName(HatStyle s);
std::vector<Note> generateHats(HatStyle style, int lengthSteps, unsigned seed, int key = 60);
enum class KickStyle { Trap = 0, Drill, BoomBap, Afro, Count };
QString kickStyleName(KickStyle s);
std::vector<Note> generateKicks(KickStyle style, int lengthSteps, unsigned seed, int key = 60);

} // namespace halfstar::music
