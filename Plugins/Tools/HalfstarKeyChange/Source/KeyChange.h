#pragma once
// A song in another key. The project is locked by the caller
#include "core/Project.h"

#include <set>

namespace halfstar::keychange {

struct Change {
    int by = 0;                             // semitones, -12 to 12
    ScaleType scale = ScaleType::None;      // the new one; None: as it is
    bool section = false;                   // the loop section only: the key of the song stays, and the scale too
    std::set<int> tracks;                   // those that move
};

// Does a track play notes that belong to a key? Not drums, nor the slices of a loop
bool melodic(const Track& t);

// A key at the same place in another scale; what is between two notes of a scale stays between them
int moved(int key, int by, int root, ScaleType from, ScaleType to);
bool canBecome(ScaleType from, ScaleType to);   // they have as many notes

// false when there is nothing to do
bool apply(Project& p, const Change& change);

} // namespace halfstar::keychange
