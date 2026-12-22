// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#include "Songwriter.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <map>
#include <set>

namespace halfstar::songwriter {

constexpr int S = TICKS_PER_STEP;

static int floorDiv(int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }

Key::Key(int scaleRoot, ScaleType scale, bool minorByDefault) : root(scaleRoot) {
    if (scale == ScaleType::None) scale = minorByDefault ? ScaleType::Minor : ScaleType::Major;
    if (scale == ScaleType::MinorPentatonic) scale = ScaleType::Minor; // five notes make no chords
    for (int s = 0; s < 12; ++s) if (noteInScale(root + s, root, scale)) steps.push_back(s);
}

int Key::note(int degree, int octaveBase) const {
    const int n = int(steps.size());
    const int oct = floorDiv(degree, n);
    return octaveBase + root + steps[size_t(degree - oct * n)] + 12 * oct;
}

int Key::snap(int key) const {
    for (int d = 0; d < 7; ++d)
        for (int k : { key - d, key + d }) {
            const int rel = ((k - root) % 12 + 12) % 12;
            if (std::find(steps.begin(), steps.end(), rel) != steps.end()) return k;
        }
    return key;
}

int Key::degreeOf(int key, int octaveBase) const {
    const int k = snap(key) - octaveBase - root;
    const int oct = floorDiv(k, 12), rel = k - oct * 12;
    const int i = int(std::find(steps.begin(), steps.end(), rel) - steps.begin());
    return i + oct * int(steps.size());
}

// ---------------------------------------------------------------------------
// Chord progressions
// ---------------------------------------------------------------------------
const std::vector<Progression>& progressions() {
    static const std::vector<Progression> list = {
        { "Trap", "i – VI – III – VII", { 1, 6, 3, 7 }, false, true, Comping::Whole },
        { "Trap", "i – iv – VI – v", { 1, 4, 6, 5 }, false, true, Comping::Whole },
        { "Trap", "i – i – VI – VII (bells)", { 1, 1, 6, 7 }, false, true, Comping::Arp },
        { "Drill", "i – VI – i – v", { 1, 6, 1, 5 }, false, true, Comping::Push },
        { "Drill", "i – iv – VI – VII", { 1, 4, 6, 7 }, false, true, Comping::Arp },
        { "Phonk", "i – i – VI – v", { 1, 1, 6, 5 }, false, true, Comping::Gallop },
        { "Phonk", "i – VII – VI – VII", { 1, 7, 6, 7 }, false, true, Comping::Whole },
        { "Boom bap & lo-fi", "ii7 – V7 – I7 – vi7", { 2, 5, 1, 6 }, true, false, Comping::Whole },
        { "Boom bap & lo-fi", "i7 – iv7 – VII7 – III7", { 1, 4, 7, 3 }, true, true, Comping::Push },
        { "Boom bap & lo-fi", "IV7 – iii7 – vi7 – I7", { 4, 3, 6, 1 }, true, false, Comping::Whole },
        { "Afrobeats", "I – V – vi – IV", { 1, 5, 6, 4 }, false, false, Comping::Offbeat },
        { "Afrobeats", "vi – IV – I – V", { 6, 4, 1, 5 }, false, false, Comping::Push },
        { "Amapiano", "i7 – VI7 – iv7 – v7", { 1, 6, 4, 5 }, true, true, Comping::Amapiano },
        { "Amapiano", "iv7 – v7 – i7 – i7", { 4, 5, 1, 1 }, true, true, Comping::Amapiano },
        { "House", "i7 – iv7 – VII7 – i7", { 1, 4, 7, 1 }, true, true, Comping::Stabs },
        { "House", "vi – IV – I – V (piano)", { 6, 4, 1, 5 }, false, false, Comping::Stabs },
        { "House", "i7 – VI7 – III7 – VII (deep)", { 1, 6, 3, 7 }, true, true, Comping::Offbeat },
        { "Techno", "i – i – i – VI", { 1, 1, 1, 6 }, false, true, Comping::Offbeat },
        { "Techno", "i – i – VII – i (stabs)", { 1, 1, 7, 1 }, true, true, Comping::Stabs },
        { "EDM", "vi – IV – I – V", { 6, 4, 1, 5 }, false, false, Comping::Push },
        { "EDM", "i – VI – III – VII", { 1, 6, 3, 7 }, false, true, Comping::Push },
        { "Drum & bass", "i7 – VI7 – III7 – VII7 (liquid)", { 1, 6, 3, 7 }, true, true, Comping::Whole },
        { "Drum & bass", "i – VI – iv – v", { 1, 6, 4, 5 }, false, true, Comping::Whole },
        { "Reggaeton", "i – VI – III – VII", { 1, 6, 3, 7 }, false, true, Comping::Dembow },
        { "Reggaeton", "i – iv – VII – III", { 1, 4, 7, 3 }, false, true, Comping::Dembow },
        { "Synthwave", "i – VI – III – VII", { 1, 6, 3, 7 }, false, true, Comping::Whole },
        { "Synthwave", "VI – VII – i – i", { 6, 7, 1, 1 }, false, true, Comping::Arp },
        { "Pop", "I – V – vi – IV", { 1, 5, 6, 4 }, false, false, Comping::Whole },
        { "Pop", "vi – IV – I – V", { 6, 4, 1, 5 }, false, false, Comping::Whole },
        { "Pop", "I – vi – IV – V", { 1, 6, 4, 5 }, false, false, Comping::Whole },
        { "R&B", "IV7 – V – iii7 – vi7", { 4, 5, 3, 6 }, true, false, Comping::Push },
        { "R&B", "ii7 – iii7 – IV7 – V", { 2, 3, 4, 5 }, true, false, Comping::Whole },
        { "Ambient", "I7 – IV7 – I7 – vi7", { 1, 4, 1, 6 }, true, false, Comping::Whole },
    };
    return list;
}

static const std::vector<std::pair<int, int>>& hits(Comping c) { // step, length in steps
    static const std::map<Comping, std::vector<std::pair<int, int>>> table = {
        { Comping::Whole, { { 0, 16 } } },
        { Comping::Offbeat, { { 2, 2 }, { 6, 2 }, { 10, 2 }, { 14, 2 } } },
        { Comping::Stabs, { { 0, 2 }, { 3, 2 }, { 6, 2 }, { 10, 2 }, { 13, 2 } } },
        { Comping::Dembow, { { 0, 3 }, { 3, 3 }, { 6, 2 }, { 8, 3 }, { 11, 3 }, { 14, 2 } } },
        { Comping::Amapiano, { { 0, 3 }, { 6, 2 }, { 10, 5 } } },
        { Comping::Gallop, { { 0, 3 }, { 3, 3 }, { 6, 4 }, { 10, 6 } } },
        { Comping::Push, { { 0, 6 }, { 6, 4 }, { 10, 6 } } },
    };
    static const std::vector<std::pair<int, int>> whole = { { 0, 16 } };
    const auto it = table.find(c);
    return it == table.end() ? whole : it->second;
}

std::vector<Note> writeProgression(const Progression& p, int scaleRoot, ScaleType scale) {
    const Key key(scaleRoot, scale, p.minor);
    std::vector<Note> out;
    double center = 62;
    for (size_t bar = 0; bar < p.degrees.size(); ++bar) {
        const int d = p.degrees[bar] - 1;
        std::vector<int> keys;
        for (int k = 0; k < (p.seventh ? 4 : 3); ++k) keys.push_back(key.note(d + 2 * k, 24));
        // the inversion closest to the previous chord: smooth voice leading, like a pianist
        std::vector<int> best;
        double bestCost = 1e9;
        for (int inv = 0; inv < int(keys.size()) * 5; ++inv) {
            std::vector<int> v = keys;
            for (int i = 0; i < inv; ++i) { v.push_back(v.front() + 12); v.erase(v.begin()); }
            double mean = 0;
            for (int k : v) mean += k;
            const double cost = std::abs(mean / double(v.size()) - center) + (bar ? 0 : inv % int(keys.size()) * 0.1);
            if (cost < bestCost) { bestCost = cost; best = v; }
        }
        center = 0;
        for (int k : best) center += k;
        center = center / double(best.size()) * 0.7 + 62 * 0.3; // does not drift away
        const int t0 = int(bar) * TICKS_PER_BAR;
        if (p.comping == Comping::Arp) {
            static const int order[8] = { 0, 1, 2, 3, 2, 1, 2, 1 };
            for (int i = 0; i < 8; ++i) {
                const int n = order[i];
                const int k = n < int(best.size()) ? best[size_t(n)] : best[size_t(n) % best.size()] + 12;
                out.push_back({ t0 + i * 2 * S, 2 * S, k, i % 4 == 0 ? 0.8f : 0.64f, 1, false });
            }
        } else {
            for (const auto& [step, len] : hits(p.comping))
                for (int k : best) out.push_back({ t0 + step * S, len * S, k, step == 0 ? 0.74f : 0.64f, 1, false });
        }
    }
    return out;
}

// ---------------------------------------------------------------------------
// Chord recognition
// ---------------------------------------------------------------------------
std::vector<ChordSpan> findChords(const std::vector<Note>& notes, int lengthTicks) {
    std::vector<ChordSpan> out;
    const int half = TICKS_PER_BAR / 2;
    for (int t = 0; t < lengthTicks; t += half) {
        // weight of each pitch class in this half bar
        double weight[12] = {};
        std::vector<int> keys;
        int lowest = INT_MAX;
        for (const Note& n : notes) {
            const int overlap = std::min(n.start + n.length, t + half) - std::max(n.start, t);
            if (overlap <= 0) continue;
            weight[n.key % 12] += overlap;
            lowest = std::min(lowest, n.key);
            if (std::find(keys.begin(), keys.end(), n.key) == keys.end()) keys.push_back(n.key);
        }
        int root = -1;
        double best = 0;
        for (int r = 0; r < 12 && !keys.empty(); ++r) {
            const double third = std::max(weight[(r + 3) % 12], weight[(r + 4) % 12]);
            const double score = weight[r] * 1.2 + third + weight[(r + 7) % 12] * 1.1 + 0.3 * std::max(weight[(r + 10) % 12], weight[(r + 11) % 12]) +
                                 (lowest % 12 == r ? half * 0.4 : 0);
            if (weight[r] > 0 && score > best) { best = score; root = r; }
        }
        if (root < 0) {
            if (!out.empty()) out.back().length += half;
            continue;
        }
        std::sort(keys.begin(), keys.end());
        if (!out.empty() && out.back().root == root && t % TICKS_PER_BAR != 0) { out.back().length += half; continue; }
        out.push_back({ t, half, root, keys });
    }
    return out;
}

// ---------------------------------------------------------------------------
// Basslines
// ---------------------------------------------------------------------------
QString bassStyleName(BassStyle s) {
    static const char* names[] = { "Trap 808", "Drill 808 (slides)", "House off-beat", "Techno rolling", "Amapiano log drum",
                                   "Reggaeton", "Drum & bass", "Walking (jazz, boom bap)", "Synthwave eighths" };
    return QString::fromLatin1(names[std::clamp(int(s), 0, int(BassStyle::Count) - 1)]);
}

std::vector<Note> writeBass(BassStyle style, const std::vector<ChordSpan>& chords, const Key& key, unsigned seed) {
    std::mt19937 rng(seed);
    auto chance = [&](int pct) { return int(rng() % 100) < pct; };
    std::vector<Note> out;
    for (size_t c = 0; c < chords.size(); ++c) {
        const auto& ch = chords[c];
        // roots between E1 and D#2, where a bass carries
        int root = 24 + ch.root;
        if (root < 28) root += 12;
        const int next = chords[(c + 1) % chords.size()].root;
        int nextRoot = 24 + next;
        if (nextRoot < 28) nextRoot += 12;
        const int steps = ch.length / S;
        auto add = [&](int step, int len, int k, float vel, bool slide = false) {
            if (step < steps) out.push_back({ ch.start + step * S, std::min(len, steps - step) * S, std::clamp(k, 0, 127), vel, 1, slide });
        };
        for (int b = 0; b < steps; b += 16) {
            const int fifth = key.snap(root + 7);
            switch (style) {
            case BassStyle::Trap:
                add(b, 6, root, 0.95f);
                if (chance(70)) add(b + 7, 3, root, 0.85f);
                add(b + 10, chance(50) ? 6 : 4, chance(35) ? root + 12 : root, 0.88f);
                if (chance(35)) add(b + 14, 2, fifth, 0.8f);
                break;
            case BassStyle::Drill:
                add(b, 6, root, 0.95f);
                add(b + 6, 2, root + 12, 0.85f, true);
                add(b + 10, 4, root, 0.9f);
                add(b + 14, 2, chance(50) ? nextRoot : fifth, 0.85f, true);
                break;
            case BassStyle::House:
                for (int s : { 2, 6, 10, 14 }) add(b + s, 2, s == 14 && chance(50) ? root + 12 : root, 0.88f);
                if (chance(40)) add(b + 13, 1, fifth, 0.7f);
                break;
            case BassStyle::Techno:
                for (int s = 0; s < 16; ++s) if (s % 4) add(b + s, 1, s == 15 && chance(40) ? root + 12 : root, s % 4 == 2 ? 0.88f : 0.66f);
                break;
            case BassStyle::LogDrum: {
                static const std::vector<std::vector<int>> grooves = { { 3, 6, 11, 14 }, { 0, 3, 6, 10, 13 }, { 3, 6, 8, 11, 14 } };
                const auto& g = grooves[rng() % grooves.size()];
                for (size_t i = 0; i < g.size(); ++i) add(b + g[i], 2, i + 1 == g.size() && chance(60) ? fifth : i % 3 == 1 ? root + 12 : root, i ? 0.85f : 0.95f);
                break;
            }
            case BassStyle::Reggaeton:
                add(b, 3, root, 0.92f); add(b + 3, 3, root, 0.82f); add(b + 6, 2, root, 0.85f);
                add(b + 8, 3, root, 0.9f); add(b + 11, 3, fifth, 0.82f); add(b + 14, 2, root, 0.82f);
                break;
            case BassStyle::DrumAndBass:
                add(b, 5, root, 0.92f); add(b + 6, 3, chance(50) ? root + 12 : root, 0.82f);
                add(b + 10, 4, fifth, 0.85f); if (chance(60)) add(b + 14, 2, key.snap(root - 2), 0.8f);
                break;
            case BassStyle::Walking: {
                const int d = key.degreeOf(root, 24);
                const int line[4] = { root, key.note(d + 2, 24), key.note(d + 4, 24), nextRoot + (nextRoot > root ? -1 : 1) };
                for (int i = 0; i < 4; ++i) add(b + i * 4, 4, line[i], i ? 0.78f : 0.88f);
                break;
            }
            default:
                for (int s = 0; s < 16; s += 2) add(b + s, 2, s % 4 == 2 ? root + 12 : root, s % 4 == 0 ? 0.86f : 0.7f);
                break;
            }
        }
    }
    return out;
}

// ---------------------------------------------------------------------------
// Melodies: a short rhythm motif, repeated and varied (A A B A), with chord notes on the
// strong beats and steps of the scale in between
// ---------------------------------------------------------------------------
QString melodyStyleName(MelodyStyle s) {
    static const char* names[] = { "Catchy hook", "Trap bells", "Phonk cowbell", "Plucked guitar", "Long lead" };
    return QString::fromLatin1(names[std::clamp(int(s), 0, int(MelodyStyle::Count) - 1)]);
}

std::vector<Note> writeMelody(MelodyStyle style, const std::vector<ChordSpan>& chords, const Key& key, int lengthTicks, unsigned seed) {
    std::mt19937 rng(seed * 2654435761u + unsigned(style));
    auto pick = [&](int n) { return int(rng() % unsigned(std::max(1, n))); };
    static const std::vector<std::vector<int>> rhythms[int(MelodyStyle::Count)] = {
        { { 0, 3, 6, 8, 12 }, { 0, 2, 4, 7, 10, 12 }, { 0, 4, 6, 10, 12, 14 } },
        { { 0, 2, 4, 6, 8, 10, 12, 14 }, { 0, 3, 6, 8, 11, 14 }, { 0, 2, 6, 8, 10, 14 } },
        { { 0, 3, 6, 10, 12 }, { 0, 3, 6, 8, 11, 14 }, { 0, 2, 3, 6, 10, 14 } },
        { { 0, 2, 3, 6, 8, 10, 11, 14 }, { 0, 3, 4, 6, 8, 11, 12, 14 } },
        { { 0, 8 }, { 0, 6, 8 }, { 0, 10, 12 } },
    };
    const auto& pool = rhythms[int(style)];
    const std::vector<int> motifA = pool[size_t(pick(int(pool.size())))], motifB = pool[size_t(pick(int(pool.size())))];
    const int base = style == MelodyStyle::Bells || style == MelodyStyle::Cowbell ? 72 : 60;
    // the moves of the motif, so that its repeats are recognizable
    std::vector<int> movesA, movesB;
    for (size_t i = 0; i < 16; ++i) {
        static const int moves[] = { -2, -1, -1, 1, 1, 2, 0, 3 };
        movesA.push_back(moves[pick(8)]);
        movesB.push_back(moves[pick(8)]);
    }
    auto chordAt = [&](int tick) -> const ChordSpan* {
        for (const auto& c : chords) if (tick >= c.start && tick < c.start + c.length) return &c;
        return nullptr;
    };
    std::vector<Note> out;
    const int bars = std::max(1, lengthTicks / TICKS_PER_BAR);
    for (int bar = 0; bar < bars; ++bar) {
        const bool b = bar % 4 == 2;
        const auto& rhythm = b ? motifB : motifA;
        const auto& moves = b ? movesB : movesA;
        int degree = b ? 4 : 2;
        for (size_t i = 0; i < rhythm.size(); ++i) {
            const int start = bar * TICKS_PER_BAR + rhythm[i] * S;
            if (start >= lengthTicks) break;
            if (i) degree = std::clamp(degree + moves[i], -2, 9);
            // the last bar of a phrase comes home
            if (bar % 4 == 3 && i + 1 == rhythm.size()) degree = 0;
            int k = key.note(degree, base);
            if (rhythm[i] % 8 == 0)
                if (const auto* c = chordAt(start)) {
                    // strong beat: nearest note of the chord
                    int best = k, dist = 99;
                    for (int note : c->keys)
                        for (int oct = -36; oct <= 48; oct += 12)
                            if (std::abs(note + oct - k) < dist) { dist = std::abs(note + oct - k); best = note + oct; }
                    k = best;
                    degree = key.degreeOf(k, base);
                }
            const int end = i + 1 < rhythm.size() ? rhythm[i + 1] : 16;
            const int len = style == MelodyStyle::Cowbell ? std::min(2, end - rhythm[i]) : end - rhythm[i];
            out.push_back({ start, len * S, std::clamp(k, 0, 127), rhythm[i] % 4 == 0 ? 0.85f : 0.68f, 1, false });
        }
    }
    return out;
}

// ---------------------------------------------------------------------------
// Note tools
// ---------------------------------------------------------------------------
static std::map<int, std::vector<Note*>> byStart(std::vector<Note>& notes) {
    std::map<int, std::vector<Note*>> m;
    for (Note& n : notes) m[n.start].push_back(&n);
    for (auto& [start, v] : m) std::sort(v.begin(), v.end(), [](Note* a, Note* b) { return a->key < b->key; });
    return m;
}

void strum(std::vector<Note>& notes, int ticksPerNote) {
    for (auto& [start, chord] : byStart(notes))
        for (size_t i = 0; i < chord.size(); ++i) {
            // positive: low to high (down-stroke); negative: high to low
            const int delay = int(ticksPerNote > 0 ? i : chord.size() - 1 - i) * std::abs(ticksPerNote);
            const int shift = std::min(delay, chord[i]->length - 1);
            chord[i]->start += shift;
            chord[i]->length -= shift;
        }
}

void chop(std::vector<Note>& notes, int gridTicks) {
    std::vector<Note> out;
    for (const Note& n : notes)
        for (int t = 0; t < n.length; t += gridTicks) {
            Note c = n;
            c.start = n.start + t;
            c.length = std::min(gridTicks, n.length - t);
            c.roll = 1;
            c.velocity = n.velocity * (t % (gridTicks * 2) ? 0.82f : 1.f);
            out.push_back(c);
        }
    notes = out;
}

void addOctave(std::vector<Note>& notes, int semitones) {
    const size_t n = notes.size();
    for (size_t i = 0; i < n; ++i) {
        Note c = notes[i];
        c.key += semitones;
        c.velocity *= 0.85f;
        if (c.key >= 0 && c.key < 128) notes.push_back(c);
    }
}

void addVoice(std::vector<Note>& notes, const Key& key, int degrees) {
    const size_t n = notes.size();
    for (size_t i = 0; i < n; ++i) {
        Note c = notes[i];
        c.key = key.note(key.degreeOf(c.key, 0) + degrees, 0);
        c.velocity *= 0.8f;
        // Not twice the same note
        const bool there = std::any_of(notes.begin(), notes.end(), [&](const Note& o) { return o.start == c.start && o.key == c.key; });
        if (c.key >= 0 && c.key < 128 && !there) notes.push_back(c);
    }
}

void mirror(std::vector<Note>& notes, const Key& key) {
    if (notes.empty()) return;
    int lo = 127, hi = 0;
    for (auto& n : notes) { lo = std::min(lo, n.key); hi = std::max(hi, n.key); }
    for (auto& n : notes) n.key = std::clamp(key.snap(lo + hi - n.key), 0, 127);
}

void reverse(std::vector<Note>& notes) {
    if (notes.empty()) return;
    int start = INT_MAX, end = 0;
    for (auto& n : notes) { start = std::min(start, n.start); end = std::max(end, n.start + n.length); }
    for (auto& n : notes) n.start = start + end - (n.start + n.length);
}

void stretch(std::vector<Note>& notes, double factor) {
    int start = INT_MAX;
    for (auto& n : notes) start = std::min(start, n.start);
    for (auto& n : notes) {
        n.start = start + int(std::round((n.start - start) * factor));
        n.length = std::max(1, int(std::round(n.length * factor)));
    }
}

void velocityRamp(std::vector<Note>& notes, float from, float to) {
    if (notes.empty()) return;
    int start = INT_MAX, end = 0;
    for (auto& n : notes) { start = std::min(start, n.start); end = std::max(end, n.start); }
    for (auto& n : notes) n.velocity = from + (to - from) * (end > start ? float(n.start - start) / float(end - start) : 1.f);
}

void fitToScale(std::vector<Note>& notes, const Key& key) {
    for (auto& n : notes) n.key = std::clamp(key.snap(n.key), 0, 127);
}

} // namespace halfstar::songwriter
