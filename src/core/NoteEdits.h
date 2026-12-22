#pragma once
// What the Piano roll does to notes, and the names of chords, without any interface.
// `picked` holds indices into the notes; empty means all of them
#include "Project.h"

#include <set>
#include <vector>

namespace halfstar::noteedits {

// Cuts the notes that are heard at a tick in two. The first parts keep their place in the list
bool split(std::vector<Note>& notes, const std::set<int>& picked, int tick);
// The picked notes of one key become a single one, from the start of the first to the end of the
// last. Returns what is picked after that, or nothing when there was nothing to join
std::set<int> join(std::vector<Note>& notes, const std::set<int>& picked);
// They stay, but are not heard; when they all are silent, they are heard again
void toggleMute(std::vector<Note>& notes, const std::set<int>& picked);
// Moves a key by some notes of the scale, or semitones without one
int step(int key, int by, int root, ScaleType scale);
// How many notes of the scale there are between two keys
int stepsBetween(int from, int to, int root, ScaleType scale);

// "30 % left", "12 cents higher"
QString panText(float pan);
QString fineText(float cents);

// "Am7", "C/E"... Empty when it is not a chord that has a name
QString chordName(const std::vector<int>& keys);
struct ChordSpan { int start, end; QString name; };
// The chords that are heard, in time order, on the first `length` ticks
std::vector<ChordSpan> chords(const std::vector<Note>& notes, int length);
// The same, also in the bars where chords are played note by note
std::vector<ChordSpan> harmony(const std::vector<Note>& notes, int bars, int barTicks);

// What writes music (grooves, Songwriter, generators) counts in 4/4. These put its notes on bars of
// another length: the end of each bar is left out, or its beginning is heard again
std::vector<Note> fromFour(const std::vector<Note>& notes, int barTicks);
std::vector<Note> toFour(const std::vector<Note>& notes, int barTicks);
// Length in 4/4 of as many bars
inline int lengthInFour(int ticks, int barTicks) { return (ticks + barTicks - 1) / barTicks * TICKS_PER_BAR; }

} // namespace halfstar::noteedits
