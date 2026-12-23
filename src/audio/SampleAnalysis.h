#pragma once
// What can be heard in a sound: its tempo, its key, the note it plays. Used when a loop is dropped
// in the arrangement and by the sampler. These take from a few milliseconds to a fraction of a
// second: never call them on the audio thread, or while holding the lock of the project.
#include "Sample.h"
#include "core/Project.h"

#include <array>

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
    ScaleType scale = ScaleType::None;   // Major or Minor; None: a single note
    float confidence = 0;
    float melodic = 0;          // 0..1: made of notes; below about 0.65, of hits (the key of a drum loop means nothing)
    bool valid() const { return root >= 0; }
};
Key key(const Sample& s);
// Key written in the name of a file ("Melody 90 BPM F#m.wav"), as sound packs do
Key keyInName(const QString& path);
bool fits(const Key& key, int root, ScaleType scale);     // no wrong note in this scale
// Semitones, -6 to 6, that bring a sound in one key to another. Relative keys (A minor and
// C major) share their notes
int semitonesTo(const Key& from, int root, ScaleType scale);

// The note a sound plays, as a MIDI key with cents (69.0 = A4, 440 Hz); below 0 when it has none
double note(const Sample& s);
// The note where a drum settles: a kick falls from high to low, and is heard at the bottom.
// Below 0 for what is mostly noise
double drumNote(const Sample& s);

// Tempo of a loop: written in its name, otherwise heard, otherwise that of the project when its
// length is a whole number of bars. 0: not a loop, it plays at its own speed
double loopTempo(const Sample& s, double projectBpm);

// How a sound sounds: the balance of its bands, its length, its attack, noise or notes. Values are
// scaled so that a difference of 1 is clearly heard, whatever the value
using Timbre = std::array<float, 14>;
Timbre timbre(const Sample& s);
float difference(const Timbre& a, const Timbre& b);     // 0: the same

} // namespace halfstar::analysis
