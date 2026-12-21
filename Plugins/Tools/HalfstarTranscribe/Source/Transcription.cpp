// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#include "Transcription.h"

#include <algorithm>
#include <cmath>

namespace halfstar::transcriber {

static int ticksOf(double seconds, const Place& p) {
    const int t = int(std::lround(seconds * p.ticksPerSecond));
    return p.grid > 0 ? (t + p.grid / 2) / p.grid * p.grid : t;
}

static int inScale(int key, const Place& p) {
    if (p.scale == ScaleType::None) return key;
    for (int by = 0; by <= 6; ++by) {
        if (noteInScale(key - by, p.scaleRoot, p.scale)) return key - by;
        if (noteInScale(key + by, p.scaleRoot, p.scale)) return key + by;
    }
    return key;
}

std::vector<Note> melodyNotes(const std::vector<HeardNote>& heard, const Place& p) {
    std::vector<Note> out;
    const int shortest = p.grid > 0 ? p.grid : TICKS_PER_STEP / 4;
    for (const HeardNote& h : heard) {
        Note n;
        n.start = std::max(0, ticksOf(h.start, p));
        if (n.start >= p.length) continue;
        n.length = std::max(shortest, ticksOf(h.end, p) - n.start);
        n.key = std::clamp(inScale(h.key + p.transpose, p), 0, 127);
        n.velocity = h.velocity;
        if (!out.empty()) {
            Note& last = out.back();
            // Two notes on the same line of the grid: the longer one was meant, the other led to it
            if (last.start == n.start) { if (n.length >= last.length) last = n; continue; }
            last.length = std::min(last.length, n.start - last.start);
        }
        out.push_back(n);
    }
    for (Note& n : out) n.length = std::min(n.length, p.length - n.start);
    return out;
}

std::vector<Note> drumNotes(const std::vector<HeardHit>& heard, Drum drum, int key, const Place& p) {
    std::vector<Note> out;
    for (const HeardHit& h : heard) {
        if (h.drum != drum) continue;
        Note n;
        n.start = std::max(0, ticksOf(h.at, p));
        if (n.start >= p.length) continue;
        if (!out.empty() && out.back().start == n.start) { out.back().velocity = std::max(out.back().velocity, h.velocity); continue; }
        n.length = std::min(TICKS_PER_STEP, p.length - n.start);
        n.key = key;
        n.velocity = h.velocity;
        out.push_back(n);
    }
    return out;
}

} // namespace halfstar::transcriber
