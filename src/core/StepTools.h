#pragma once
// Edits of one row of the Sequencer (the pattern of a clip), without any interface
#include "Project.h"

namespace halfstar::steps {

void fill(Pattern& p, int every, int key);           // a hit every n steps, keeping those that exist
void shift(Pattern& p, int by);                      // steps, wrapping around
void reverse(Pattern& p);
void humanize(Pattern& p, float amount, unsigned seed);   // velocities, a little uneven
void accent(Pattern& p, int every);                  // loud on the beat, softer between
void vary(Pattern& p, int every, float chance);      // what is not on the beat plays only some of the time
void ramp(Pattern& p, bool up);                      // crescendo / decrescendo

} // namespace halfstar::steps
