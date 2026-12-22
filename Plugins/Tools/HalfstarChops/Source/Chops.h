#pragma once
// The syllables of a voice that can be played as an instrument, and the track that plays one of them
#include "audio/Voice.h"
#include "core/Project.h"

#include <vector>

namespace halfstar::chops {

struct Chop {
    double from = 0, to = 0;    // seconds in the sound, with the consonant that begins it
    float pitch = 60;           // MIDI key with cents
};
// Those that hold a note the best between two moments, in the order they are sung
std::vector<Chop> find(const voice::Contour& contour, double from, double to, size_t most = 8);

struct Options {
    int style = 0;              // songwriter::MelodyStyle
    unsigned seed = 1;
    bool hold = false;          // long notes last as long as they are written
};
// A sampler tuned to the sound, with a melody on the loop section, over what the other tracks play. The
// project is locked by the caller. Returns the track
int write(Project& p, const QString& name, const QString& file, float pitch, const Options& options);

} // namespace halfstar::chops
