#pragma once
// Automation: the shape of the curves, and the parameters they move while the song plays.
#include "Project.h"

#include <functional>

namespace halfstar::automation {

constexpr float MAX_CURVE = 6.f;    // bend of a segment at curve = 1

// Progress (0..1) along a segment, for t in 0..1. curve: 0 straight, > 0 slow then fast, < 0 fast then slow
float bend(float t, float curve);
// The curve that passes at `progress` in the middle of a segment (what a drag of its handle asks for)
float curveThrough(float progress);
// Value of a clip at a tick of its own time
float valueAt(const std::vector<AutoPoint>& points, double tick);
// Cuts the points in two: both parts keep the exact shape. The right part starts at `tick`
void split(std::vector<AutoPoint>& left, std::vector<AutoPoint>& right, int tick);

// Moves every automated parameter to its value at this tick of the song. Between two clips a
// parameter keeps the end of the last one; before the first clip it has its resting value.
// Macros and LFOs move on top of that (core/Modulation.h).
// place(param): where the song is for this parameter, when what it changes is heard late; empty: at `tick`
using Place = std::function<double(const QString&)>;
void apply(Project& p, double tick, bool curves = true, const Place& place = {});     // false: LFOs and macros only
// Back to the resting values, when the song stops
void release(Project& p);

} // namespace halfstar::automation
