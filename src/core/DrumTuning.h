#pragma once
// Drums in tune with the song: a kick a little beside the key of the bass makes both sound weak
#include "Pads.h"

namespace halfstar::drumtuning {

struct Tuned { int pad; double note; float pitch; };       // the note it plays at the pitch 0, the pitch it needs
// The pads that have a note, brought to the nearest one that is always right: the key or its fifth, and
// its third too for what is not at the bottom. Hi-hats, claps and other noises are left alone.
// Reads the sounds: not while the song is held
std::vector<Tuned> toKey(const Track& kit, int root, ScaleType scale);

// How far a note is from the nearest right one, in semitones
float away(double note, int root, ScaleType scale, bool low);

} // namespace halfstar::drumtuning
