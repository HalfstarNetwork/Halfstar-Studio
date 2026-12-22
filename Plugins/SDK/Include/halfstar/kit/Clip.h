#pragma once
// How a peak is cut: shared by the Clipper and by its graph, so that both agree
#include <cmath>

namespace halfstar::dsp {

// size: 0 and up, 1 is the ceiling. softness: 0 a sharp edge, 1 rounded from a quarter of the way
inline float clipped(float size, float softness) {
    const float knee = 1 - 0.75f * softness;        // straight up to there, then bent towards the ceiling
    if (size <= knee) return size;
    if (knee > 0.999f) return 1.f;
    return knee + (1 - knee) * std::tanh((size - knee) / (1 - knee));
}

} // namespace halfstar::dsp
