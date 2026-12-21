#include "MusicTools.h"

#include <algorithm>
#include <map>
#include <random>

namespace halfstar::music {

QString chordName(Chord c) {
    static const char* names[] = { "Single note", "Major", "Minor", "Diminished", "Augmented", "Sus2", "Sus4", "Major 7",
                                   "Minor 7", "Dominant 7", "Add 9", "Power (5th)", "Scale triad", "Scale 7th" };
    return QString::fromLatin1(names[std::clamp(int(c), 0, int(Chord::Count) - 1)]);
}

static std::vector<int> scaleSteps(ScaleType s) {
    switch (s) {
    case ScaleType::Major: return { 0, 2, 4, 5, 7, 9, 11 };
    case ScaleType::HarmonicMinor: return { 0, 2, 3, 5, 7, 8, 11 };
    case ScaleType::Phrygian: return { 0, 1, 3, 5, 7, 8, 10 };
    case ScaleType::Dorian: return { 0, 2, 3, 5, 7, 9, 10 };
    case ScaleType::MinorPentatonic: return { 0, 3, 5, 7, 10 };
    default: return { 0, 2, 3, 5, 7, 8, 10 }; // natural minor (also used for "None")
    }
}

std::vector<int> chordKeys(int root, Chord c, int scaleRoot, ScaleType scale) {
    switch (c) {
    case Chord::Major: return { root, root + 4, root + 7 };
    case Chord::Minor: return { root, root + 3, root + 7 };
    case Chord::Diminished: return { root, root + 3, root + 6 };
    case Chord::Augmented: return { root, root + 4, root + 8 };
    case Chord::Sus2: return { root, root + 2, root + 7 };
    case Chord::Sus4: return { root, root + 5, root + 7 };
    case Chord::Major7: return { root, root + 4, root + 7, root + 11 };
    case Chord::Minor7: return { root, root + 3, root + 7, root + 10 };
    case Chord::Dominant7: return { root, root + 4, root + 7, root + 10 };
    case Chord::Add9: return { root, root + 4, root + 7, root + 14 };
    case Chord::Power: return { root, root + 7, root + 12 };
    case Chord::ScaleTriad:
    case Chord::ScaleSeventh: {
        // Stack every other scale degree from the clicked note (snapped into the scale)
        const auto steps = scaleSteps(scale);
        const int n = int(steps.size());
        int rel = ((root - scaleRoot) % 12 + 12) % 12;
        int degree = 0;
        for (int i = 0; i < n; ++i) if (steps[size_t(i)] <= rel) degree = i;
        const int base = root - (rel - steps[size_t(degree)]);
        std::vector<int> keys;
        const int count = c == Chord::ScaleTriad ? 3 : 4;
        for (int k = 0; k < count; ++k) {
            const int idx = degree + 2 * k;
            keys.push_back(base - steps[size_t(degree)] + steps[size_t(idx % n)] + 12 * (idx / n));
        }
        return keys;
    }
    default: return { root };
    }
}

QString arpModeName(ArpMode m) {
    static const char* names[] = { "Up", "Down", "Up and down", "Random" };
    return QString::fromLatin1(names[std::clamp(int(m), 0, int(ArpMode::Count) - 1)]);
}

std::vector<Note> arpeggiate(const std::vector<Note>& notes, ArpMode mode, int rateTicks, float gate) {
    if (notes.empty() || rateTicks <= 0) return notes;
    // Group notes by start time: each group is one chord
    std::map<int, std::vector<Note>> groups;
    for (const Note& n : notes) groups[n.start].push_back(n);
    std::vector<Note> out;
    std::mt19937 rng(12345);
    for (auto& [start, chord] : groups) {
        std::sort(chord.begin(), chord.end(), [](auto& a, auto& b) { return a.key < b.key; });
        int span = 0;
        for (auto& n : chord) span = std::max(span, n.length);
        std::vector<Note> order = chord;
        if (mode == ArpMode::Down) std::reverse(order.begin(), order.end());
        if (mode == ArpMode::UpDown && chord.size() > 2)
            for (int i = int(chord.size()) - 2; i > 0; --i) order.push_back(chord[size_t(i)]);
        const int steps = std::max(1, span / rateTicks);
        for (int s = 0; s < steps; ++s) {
            Note n = mode == ArpMode::Random ? order[rng() % order.size()] : order[size_t(s) % order.size()];
            n.start = start + s * rateTicks;
            n.length = std::max(1, int(rateTicks * gate));
            n.roll = 1;
            out.push_back(n);
        }
    }
    return out;
}

void humanize(std::vector<Note>& notes, float velocityAmount, int timingTicks, unsigned seed) {
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> v(-1.f, 1.f);
    for (Note& n : notes) {
        n.velocity = std::clamp(n.velocity + v(rng) * 0.25f * velocityAmount, 0.05f, 1.f);
        if (timingTicks > 0) n.start = std::max(0, n.start + int(std::round(v(rng) * timingTicks)));
    }
}

void quantize(std::vector<Note>& notes, int gridTicks, float strength, int length) {
    if (gridTicks <= 1) return;
    for (Note& n : notes) {
        const int target = int(std::round(double(n.start) / gridTicks)) * gridTicks;
        const int from = n.start;
        n.start = n.start + int(std::round((target - n.start) * strength));
        if (length > 0 && from < length && n.start >= length) n.start -= length;
    }
}

void legato(std::vector<Note>& notes) {
    std::sort(notes.begin(), notes.end(), [](auto& a, auto& b) { return a.start < b.start; });
    for (size_t i = 0; i + 1 < notes.size(); ++i) {
        size_t j = i + 1;
        while (j < notes.size() && notes[j].start == notes[i].start) ++j;
        if (j < notes.size()) notes[i].length = std::max(1, notes[j].start - notes[i].start);
    }
}

QString hatStyleName(HatStyle s) {
    static const char* names[] = { "Trap (eighths + rolls)", "Drill (bouncy triplets)", "Boom bap (swung eighths)",
                                   "Bounce (sixteenths)", "Random rolls" };
    return QString::fromLatin1(names[std::clamp(int(s), 0, int(HatStyle::Count) - 1)]);
}

std::vector<Note> generateHats(HatStyle style, int lengthSteps, unsigned seed, int key) {
    std::mt19937 rng(seed);
    std::uniform_int_distribution<int> pct(0, 99);
    std::vector<Note> out;
    auto add = [&](int step, float vel, int roll = 1) {
        out.push_back({ step * TICKS_PER_STEP, TICKS_PER_STEP, key, vel, roll, false });
    };
    for (int bar = 0; bar * 16 < lengthSteps; ++bar) {
        const int b = bar * 16;
        switch (style) {
        case HatStyle::Trap:
            for (int s = 0; s < 16; s += 2) {
                int roll = 1;
                const int r = pct(rng);
                if (s % 8 == 6 && r < 45) roll = r < 15 ? 4 : (r < 30 ? 3 : 2);
                if (s == 14 && r >= 45 && r < 70) roll = 3;
                add(b + s, s % 4 == 0 ? 0.85f : 0.62f, roll);
            }
            break;
        case HatStyle::Drill: {
            const int pattern[] = { 0, 3, 6, 8, 11, 14 };
            for (int s : pattern) add(b + s, s % 4 == 0 ? 0.8f : 0.6f, (s == 3 || s == 11) && pct(rng) < 60 ? 3 : 1);
            if (pct(rng) < 40) add(b + 15, 0.5f, 2);
            break;
        }
        case HatStyle::BoomBap:
            for (int s = 0; s < 16; s += 2) add(b + s, s % 4 == 0 ? 0.8f : 0.55f);
            if (pct(rng) < 50) add(b + 7, 0.4f);
            break;
        case HatStyle::Bounce:
            for (int s = 0; s < 16; ++s) add(b + s, s % 4 == 0 ? 0.85f : (s % 2 == 0 ? 0.65f : 0.4f));
            break;
        default:
            for (int s = 0; s < 16; s += 2) {
                const int r = pct(rng);
                add(b + s, 0.55f + float(pct(rng)) / 400.f, r < 25 ? 2 + r % 3 : (r < 32 ? 6 : 1));
            }
            break;
        }
    }
    out.erase(std::remove_if(out.begin(), out.end(), [&](const Note& n) { return n.start >= lengthSteps * TICKS_PER_STEP; }), out.end());
    return out;
}

QString kickStyleName(KickStyle s) {
    static const char* names[] = { "Trap", "Drill", "Boom bap", "Afro" };
    return QString::fromLatin1(names[std::clamp(int(s), 0, int(KickStyle::Count) - 1)]);
}

std::vector<Note> generateKicks(KickStyle style, int lengthSteps, unsigned seed, int key) {
    std::mt19937 rng(seed);
    std::uniform_int_distribution<int> pct(0, 99);
    // Each style: a fixed anchor + a pool of optional hits picked at random
    struct Recipe { std::vector<int> fixed, optional; int picks; };
    Recipe r;
    switch (style) {
    case KickStyle::Drill: r = { { 0 }, { 6, 10, 11, 13, 14 }, 2 }; break;
    case KickStyle::BoomBap: r = { { 0, 10 }, { 3, 7, 13, 15 }, 1 }; break;
    case KickStyle::Afro: r = { { 0, 6, 8 }, { 3, 11, 14 }, 1 }; break;
    default: r = { { 0 }, { 3, 7, 9, 10, 11, 14 }, 2 }; break;
    }
    std::vector<Note> out;
    for (int bar = 0; bar * 16 < lengthSteps; ++bar) {
        std::vector<int> hits = r.fixed;
        std::vector<int> pool = r.optional;
        std::shuffle(pool.begin(), pool.end(), rng);
        for (int i = 0; i < r.picks && i < int(pool.size()); ++i) hits.push_back(pool[size_t(i)]);
        for (int s : hits) out.push_back({ (bar * 16 + s) * TICKS_PER_STEP, TICKS_PER_STEP, key, s == 0 ? 0.95f : 0.85f - pct(rng) / 500.f, 1, false });
    }
    out.erase(std::remove_if(out.begin(), out.end(), [&](const Note& n) { return n.start >= lengthSteps * TICKS_PER_STEP; }), out.end());
    return out;
}

} // namespace halfstar::music
