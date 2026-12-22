// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#pragma once
// Chords under a melody: those that hold its notes, in an order that sounds natural
#include "Harmony.h"

namespace halfstar::harmony {

// The key that a melody is in: Major or Minor, None when there is nothing to tell
struct Home { int root = 0; ScaleType scale = ScaleType::None; };
Home homeOf(const std::vector<Note>& melody);

// One chord for each part of `slot` ticks. variant: 0 the best ones, then others that go well too
std::vector<Chord> under(const std::vector<Note>& melody, int parts, int slot, int barTicks, int root, ScaleType scale, Kind kind, int variant);

} // namespace halfstar::harmony
