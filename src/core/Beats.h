#pragma once
// A song that follows someone who plays without a metronome: the beats are found in the recording, and
// the tempo of the song goes with them, bar after bar. The recording itself is not touched
#include "Project.h"

#include <vector>

namespace halfstar {
struct Sample;
}

namespace halfstar::beats {

struct Beat { double at = 0; float low = 0, strength = 0; };      // seconds in the sound; how much begins there, in the bass and in all

// Empty when there is no regular beat. around: the tempo that is expected, the listener's choice between
// a tempo and its double
std::vector<Beat> find(const Sample& s, double around = 110);
// One more between each, and one out of several: the same music, counted in another way
std::vector<Beat> twice(const std::vector<Beat>& beats);
std::vector<Beat> every(const std::vector<Beat>& beats, int step, int from);
// The one that begins a bar: 0..beatsInBar-1, the strongest in the bass
int firstOfBar(const std::vector<Beat>& beats, int beatsInBar);

// Gives the tempo of the clip to the song, with bars that begin on beats[first] and every bar after.
// The clip is moved so that it begins on a bar line; the others of together, recorded with it, too.
// The project is locked. false: there is not even a bar in the part that is heard
bool follow(Project& p, int clip, const std::vector<Beat>& beats, int first, const std::vector<int>& together = {});
// What the song does now with this clip: which beat begins a bar, -1: its bars are elsewhere
int firstNow(const Project& p, const Clip& c, const std::vector<Beat>& beats);

} // namespace halfstar::beats
