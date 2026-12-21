#include "StepTools.h"

#include <algorithm>
#include <random>

namespace halfstar::steps {

static int length(const Pattern& p) { return std::max(TICKS_PER_STEP, p.length); }

void fill(Pattern& p, int every, int key) {
    for (int at = 0; at < length(p); at += every * TICKS_PER_STEP) {
        if (std::any_of(p.notes.begin(), p.notes.end(), [at](const Note& n) { return n.start == at; })) continue;
        Note n;
        n.start = at;
        n.length = TICKS_PER_STEP;
        n.key = key;
        p.notes.push_back(n);
    }
}

void shift(Pattern& p, int by) {
    const int len = length(p);
    for (Note& n : p.notes) n.start = ((n.start + by * TICKS_PER_STEP) % len + len) % len;
}

void reverse(Pattern& p) {
    const int len = length(p);
    for (Note& n : p.notes) n.start = ((len - TICKS_PER_STEP - n.start) % len + len) % len;
}

void humanize(Pattern& p, float amount, unsigned seed) {
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> d(-amount, amount);
    for (Note& n : p.notes) n.velocity = std::clamp(n.velocity + d(rng), 0.1f, 1.f);
}

void accent(Pattern& p, int every) {
    for (Note& n : p.notes) n.velocity = n.start % (every * TICKS_PER_STEP) == 0 ? 0.95f : 0.6f;
}

void vary(Pattern& p, int every, float chance) {
    for (Note& n : p.notes) n.chance = n.start % (every * TICKS_PER_STEP) == 0 ? 1.f : chance;
}

void ramp(Pattern& p, bool up) {
    for (Note& n : p.notes) {
        const float x = float(n.start) / float(length(p));
        n.velocity = 0.3f + 0.7f * (up ? x : 1.f - x);
    }
}

} // namespace halfstar::steps
