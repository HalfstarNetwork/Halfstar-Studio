#pragma once
// The sounds between two parts of a song, computed to the length that is wanted
#include <vector>

namespace halfstar::sweeps {

struct Stereo {
    std::vector<float> left, right;
};

enum class Kind { Rise, Tone, Echo, Fall, Impact, Count };
// Those that end where the part begins; the others begin with it
inline bool before(Kind k) { return k <= Kind::Echo; }

// key: MIDI, where a rising tone arrives and what an impact is tuned to
Stereo make(Kind kind, double seconds, float sampleRate, int key);

// The echo of a sound, backwards: it grows out of nothing, up to the sound itself
Stereo reversedEcho(const Stereo& sound, double seconds, float sampleRate);

} // namespace halfstar::sweeps
