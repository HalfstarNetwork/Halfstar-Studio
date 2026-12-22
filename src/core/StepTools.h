#pragma once
// Edits of one row of the Sequencer (the pattern of a clip), without any interface
#include "Project.h"

namespace halfstar::steps {

// Length of the row, which repeats inside its clip: rows of different lengths turn around each other.
// Shorter: the steps left out are kept aside, and come back with a longer row. Longer than it ever
// was: it goes on with its repeats, and sounds the same
void setLength(Pattern& p, int steps);
void fill(Pattern& p, int every, int key);           // a hit every n steps, keeping those that exist
void shift(Pattern& p, int by);                      // steps, wrapping around
void reverse(Pattern& p);
void humanize(Pattern& p, float amount, unsigned seed);   // velocities, a little uneven
void accent(Pattern& p, int every);                  // loud on the beat, softer between
void vary(Pattern& p, int every, float chance);      // what is not on the beat plays only some of the time
void ramp(Pattern& p, bool up);                      // crescendo / decrescendo

// Timing: how many ticks a note is before (negative) or after its step, less than half a step
constexpr int MOST_OFF = TICKS_PER_STEP / 2 - 1;
int offsetOf(const Note& n);
void setOffset(Note& n, int ticks);         // stays on its step; the first one cannot be early
void nudge(Pattern& p, int ticks);          // every note, on top of what it has
void loosen(Pattern& p, int ticks, unsigned seed);      // each one by chance, up to this much
} // namespace halfstar::steps
