#pragma once
// What can be heard in a sound: its tempo, its key, the note it plays. Used when a loop is dropped
// in the arrangement and by the sampler. These take from a few milliseconds to a fraction of a
// second: never call them on the audio thread, or while holding the lock of the project.
#include "Sample.h"
#include "core/Project.h"

namespace halfstar::analysis {

struct Tempo {
    double bpm = 0;             // 0: no regular beat
    float confidence = 0;       // 0..1
};
// wanted: the tempo of the project. A beat can be counted twice as fast or twice as slow: the
// count closest to it is chosen when both are possible
Tempo tempo(const Sample& s, double wanted = 120);

struct Key {
    int root = -1;              // 0 = C; -1: no clear key (drums, noises)
    ScaleType scale = ScaleType::None;   // Major or Minor
    float confidence = 0;
    bool valid() const { return root >= 0; }
};
Key key(const Sample& s);
// Semitones, -6 to 6, that bring a sound in one key to another. Relative keys (A minor and
// C major) share their notes
int semitonesTo(const Key& from, int root, ScaleType scale);

// The note a sound plays, as a MIDI key with cents (69.0 = A4, 440 Hz); below 0 when it has none
double note(const Sample& s);

// Tempo of a loop: written in its name, otherwise heard, otherwise that of the project when its
// length is a whole number of bars. 0: not a loop, it plays at its own speed
double loopTempo(const Sample& s, double projectBpm);

// Moments where something begins, in seconds: a hit, a word, a plucked note. Placed to the millisecond
std::vector<double> hits(const Sample& s);

} // namespace halfstar::analysis
