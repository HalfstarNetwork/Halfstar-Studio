#pragma once
// The hits of a recording put where they should be: a clip keeps, for some moments of its sound, the
// place where they are heard. Between two of them the sound is stretched. For clips that follow the
// tempo (Clip::tempoSync)
#include "Project.h"

#include <vector>

namespace halfstar {
struct Sample;
}

namespace halfstar::warp {

// Between the ticks of a clip, counted from the beginning of its sound, and the seconds in the file
double secondsAt(const Clip& c, double tick);
double tickAt(const Clip& c, double seconds);

// When something begins in a sound, in seconds: a hit, a note, a syllable
std::vector<double> onsets(const Sample& s);
// Brings what begins in the part that is heard to the nearest multiple of grid, or a part of the way
// there. From the recording: twice is the same as once. false: there was nothing to move
bool tighten(Clip& c, const std::vector<double>& onsets, int grid, double strength, double projectBpm);

// The same with another voice for a guide, a double or a choir sung along with it: what begins in both
// begins together. guide: ticks in the song, from placesOf(). What only one of them sings stays free
std::vector<double> placesOf(const Clip& c, const std::vector<double>& onsets, double projectBpm);
bool follow(Clip& c, const std::vector<double>& onsets, const std::vector<double>& guide, double projectBpm);

// By hand. A point stays between its neighbours, and nothing is stretched beyond four times
void move(Clip& c, size_t point, int tick);
void add(Clip& c, int tick);        // the sound is as before: it holds this moment there
void remove(Clip& c, size_t point);

} // namespace halfstar::warp
