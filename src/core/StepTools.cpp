#include "StepTools.h"

#include <algorithm>
#include <random>

namespace halfstar::steps {

static int length(const Pattern& p) { return std::max(TICKS_PER_STEP, p.length); }

void setLength(Pattern& p, int steps) {
    const int was = length(p), now = std::max(1, steps) * TICKS_PER_STEP;
    const bool aside = std::any_of(p.notes.begin(), p.notes.end(), [&](const Note& n) { return n.start >= was; });
    if (now > was && !aside) {
        const std::vector<Note> once = p.notes;
        for (int at = was; at < now; at += was)
            for (Note n : once) if (n.start += at; n.start < now) p.notes.push_back(n);
    }
    p.length = now;
}

// The step a note is on: it can be a little early or late
static int stepOf(const Note& n) { return (n.start + TICKS_PER_STEP / 2) / TICKS_PER_STEP * TICKS_PER_STEP; }

static Note hit(int at, int key, float velocity) {
    Note n;
    n.start = at;
    n.length = TICKS_PER_STEP;
    n.key = key;
    n.velocity = velocity;
    return n;
}

void fill(Pattern& p, int every, int key) {
    for (int at = 0; at < length(p); at += every * TICKS_PER_STEP) {
        if (std::any_of(p.notes.begin(), p.notes.end(), [at](const Note& n) { return stepOf(n) == at; })) continue;
        p.notes.push_back(hit(at, key, Note {}.velocity));
    }
}

void write(Pattern& p, const std::vector<Note>& notes, int key, bool pads) {
    if (pads) std::erase_if(p.notes, [key](const Note& n) { return n.key == key; });
    else p.notes.clear();
    for (Note n : notes) { n.key = key; p.notes.push_back(n); }
}

void spread(Pattern& p, int hits, int over, int key) {
    over = std::max(1, over);
    hits = std::clamp(hits, 1, over);
    const int len = length(p);
    std::erase_if(p.notes, [len](const Note& n) { return n.start < len; });
    // The remainder of a division shares the steps out as evenly as they can be, the first hit on the first step
    for (int s = 0; s * TICKS_PER_STEP < len; ++s)
        if (const int at = s % over; at * hits % over < hits) p.notes.push_back(hit(s * TICKS_PER_STEP, key, at == 0 ? 0.95f : 0.75f));
}

void ending(Pattern& p, Ending how, int key, int barTicks, unsigned seed) {
    const int len = length(p), part = std::min(len, how == Ending::Sixteenths || how == Ending::Roll ? PPQ : barTicks);
    const int from = (len - part + TICKS_PER_STEP - 1) / TICKS_PER_STEP * TICKS_PER_STEP;
    std::erase_if(p.notes, [&](const Note& n) { return stepOf(n) >= from && n.start < len; });
    const int steps = std::max(1, (len - from) / TICKS_PER_STEP);
    std::minstd_rand random(seed);
    const auto draw = [&random](int n) { return int(random() % unsigned(n)); };
    for (int s = 0; s < steps; ++s) {
        const float x = float(s + 1) / float(steps);
        Note n = hit(from + s * TICKS_PER_STEP, key, 0.45f + 0.5f * x);
        switch (how) {
        case Ending::Roll:
            n.roll = x > 0.5f ? 3 : 2;
            break;
        case Ending::BuildUp:   // twice as fast in each half, then in each quarter
            if (x <= 0.5f ? s % 4 != 0 : x <= 0.75f && s % 2 != 0) continue;
            if (x > 0.875f) n.roll = 2;
            break;
        case Ending::Chance:
            if (draw(100) >= int(35 + 45 * x)) continue;
            n.velocity = 0.5f + 0.05f * float(draw(10));
            if (draw(5) == 0) n.roll = 2 + draw(2);
            break;
        default: break;
        }
        p.notes.push_back(n);
    }
}

void shift(Pattern& p, int by) {
    const int len = length(p);
    for (Note& n : p.notes) if (n.start < len) n.start = ((n.start + by * TICKS_PER_STEP) % len + len) % len;
}

void reverse(Pattern& p) {
    const int len = length(p);
    for (Note& n : p.notes) if (n.start < len) n.start = ((len - TICKS_PER_STEP - n.start) % len + len) % len;
}

void humanize(Pattern& p, float amount, unsigned seed) {
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> d(-amount, amount);
    for (Note& n : p.notes) n.velocity = std::clamp(n.velocity + d(rng), 0.1f, 1.f);
}

void accent(Pattern& p, int every) {
    for (Note& n : p.notes) n.velocity = stepOf(n) % (every * TICKS_PER_STEP) == 0 ? 0.95f : 0.6f;
}

void vary(Pattern& p, int every, float chance) {
    for (Note& n : p.notes) n.chance = stepOf(n) % (every * TICKS_PER_STEP) == 0 ? 1.f : chance;
}

void ramp(Pattern& p, bool up) {
    for (Note& n : p.notes) {
        const float x = float(n.start) / float(length(p));
        n.velocity = 0.3f + 0.7f * (up ? x : 1.f - x);
    }
}

int offsetOf(const Note& n) { return n.start - stepOf(n); }

void setOffset(Note& n, int ticks) { n.start = std::max(0, stepOf(n) + std::clamp(ticks, -MOST_OFF, MOST_OFF)); }

void nudge(Pattern& p, int ticks) { for (Note& n : p.notes) setOffset(n, offsetOf(n) + ticks); }

void loosen(Pattern& p, int ticks, unsigned seed) {
    std::minstd_rand random(seed);
    std::uniform_int_distribution<int> by(-ticks, ticks);
    for (Note& n : p.notes) setOffset(n, offsetOf(n) + by(random));
}

} // namespace halfstar::steps
