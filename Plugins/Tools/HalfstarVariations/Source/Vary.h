#pragma once
// Other notes that say nearly the same thing: what is strong stays, what is between changes
#include "core/Project.h"

#include <vector>

namespace halfstar::variations {

struct Music {
    bool drums = false;             // hits, whose keys do not move
    int root = 0;
    ScaleType scale = ScaleType::None;      // None: the notes that are already played are the only ones to be used
    int barTicks = TICKS_PER_BAR;
    int length = TICKS_PER_BAR;     // of the pattern; notes after it are left alone
    std::vector<Note> around;       // what the other tracks play at the same time, in the ticks of the pattern
};

// amount: 0 nearly nothing, 1 as much as can be while it is still the same music. The same seed gives the same notes
std::vector<Note> vary(const std::vector<Note>& notes, const Music& music, float amount, unsigned seed);

} // namespace halfstar::variations
