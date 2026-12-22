#pragma once
// Audio clips in time: the hits and the words of a recording move to the grid (Clip::quantize), and
// clips follow a tempo that changes. The sound is stretched between these places; its pitch stays.
#include "Project.h"
#include "audio/Sample.h"

#include <vector>

namespace halfstar::timing {

// A place of the sound, in ticks from its beginning: as it was recorded, and where it is played
struct Knot { double natural, played; };

// Moments of the hits of a sound, in seconds. Heard once, then kept. Takes a moment the first time:
// neither on the audio thread nor while holding the lock of the project
std::vector<double> hits(const QString& path);
std::vector<double> knownHits(const QString& path);     // the same if they were already heard, otherwise none: never waits

bool isQuantized(const Clip& c);
// Where the hits of a clip go, sorted; empty when they stay in place
std::vector<Knot> knots(const Clip& c, const std::vector<double>& hits);
double naturalOf(const std::vector<Knot>& knots, double played);
double playedOf(const std::vector<Knot>& knots, double natural);

// How to stretch the sound of a clip. Empty: the same way all along
std::vector<SampleCache::Place> stretch(const Clip& c, const TempoMap& map, const std::vector<TempoPoint>& tempos, const std::vector<double>& hits);

} // namespace halfstar::timing
