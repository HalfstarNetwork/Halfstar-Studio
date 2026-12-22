// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#include "Fitting.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace halfstar::harmony {

Home homeOf(const std::vector<Note>& melody) {
    std::array<double, 12> heard {};
    double all = 0;
    for (const Note& n : melody) if (!n.mute) { heard[size_t(((n.key % 12) + 12) % 12)] += n.length; all += n.length; }
    if (all <= 0) return {};
    // How much each note is heard in music that is in C major, and in C minor (Krumhansl and Kessler, 1982)
    static constexpr double PROFILES[2][12] = { { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 }, { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 } };
    // A song ends at home more often than not
    const auto last = std::max_element(melody.begin(), melody.end(), [](const Note& a, const Note& b) { return a.start < b.start; });
    Home best;
    double most = -1e9;
    for (int minor = 0; minor < 2; ++minor) {
        double mean = 0, spread = 0;
        for (const double x : PROFILES[minor]) mean += x / 12;
        for (const double x : PROFILES[minor]) spread += (x - mean) * (x - mean);
        for (int root = 0; root < 12; ++root) {
            double sum = 0;
            for (int k = 0; k < 12; ++k) sum += (heard[size_t((root + k) % 12)] / all - 1.0 / 12) * (PROFILES[minor][k] - mean);
            sum /= std::sqrt(spread);
            if (last->key % 12 == root) sum += 0.03;
            if (sum > most) { most = sum; best = { root, minor ? ScaleType::Minor : ScaleType::Major }; }
        }
    }
    return best;
}

std::vector<Chord> under(const std::vector<Note>& melody, int parts, int slot, int barTicks, int root, ScaleType scale, Kind kind, int variant) {
    if (parts < 1 || slot < 1) return {};
    const std::vector<Option> choices = options(root, scale, kind, nullptr);
    const size_t count = choices.size();
    std::vector<std::vector<bool>> holds;       // the notes of each chord, 0 = C
    for (const Option& o : choices) {
        std::vector<bool> notes(12, false);
        for (const int s : o.chord.steps()) notes[size_t((o.chord.root + s) % 12)] = true;
        holds.push_back(std::move(notes));
    }
    // From one chord to the next
    std::vector<std::vector<double>> way(count, std::vector<double>(count));
    for (size_t from = 0; from < count; ++from) {
        const auto after = options(root, scale, kind, &choices[from].chord);
        for (size_t to = 0; to < count; ++to) way[from][to] = from == to ? -0.12 : choices[from].chord.root == choices[to].chord.root ? -0.3 : -0.22 + 0.16 * after[to].follows;
    }
    const auto taste = [variant](size_t place, size_t chord) {      // the same each time for a variant
        if (!variant) return 0.0;
        unsigned h = unsigned(variant) * 2654435761u ^ unsigned(place) * 40503u ^ unsigned(chord) * 2246822519u;
        h ^= h >> 15; h *= 2246822519u; h ^= h >> 13;
        return 1.3 * (double(h % 1000) / 1000 - 0.5);
    };
    const auto suits = [&](size_t place, size_t chord) {
        const int from = int(place) * slot, to = from + slot;
        double good = 0, all = 0;
        for (const Note& n : melody) {
            const int heard = std::min(to, n.start + n.length) - std::max(from, n.start);
            if (n.mute || heard <= 0) continue;
            const int beat = n.start % barTicks;
            const bool strong = beat % PPQ < TICKS_PER_STEP / 2 || beat % PPQ > PPQ - TICKS_PER_STEP / 2 || n.start < from;
            const double weight = heard * (strong ? 1.6 : 1.0);
            // A short note between two beats only passes: it may be foreign to the chord
            const bool passes = !strong && n.length <= PPQ / 2;
            good += weight * (holds[chord][size_t(((n.key % 12) + 12) % 12)] ? 1.0 : passes ? -0.15 : -0.8);
            all += weight;
        }
        double score = all > 0 ? 1.4 * good / all : 0;
        const Option& o = choices[chord];
        if (!o.inKey) score -= 0.6;
        if (o.chord.type.startsWith(QLatin1String("dim")) || o.chord.type == QLatin1String("m7b5")) score -= 0.35;
        const int degree = (o.chord.root - root + 12) % 12;
        if (place == 0 && degree == 0) score += 0.3;
        if (place + 1 == size_t(parts) && parts > 1 && (degree == 0 || degree == 7 || degree == 10)) score += 0.12;       // home, or on its way there again
        return score + taste(place, chord);
    };
    // The best way through all of them
    std::vector<std::vector<int>> came(size_t(parts), std::vector<int>(count, -1));
    std::vector<double> best(count);
    for (size_t c = 0; c < count; ++c) best[c] = suits(0, c);
    for (size_t s = 1; s < size_t(parts); ++s) {
        std::vector<double> next(count, -1e18);
        for (size_t c = 0; c < count; ++c) {
            for (size_t b = 0; b < count; ++b) if (const double x = best[b] + way[b][c]; x > next[c]) { next[c] = x; came[s][c] = int(b); }
            next[c] += suits(s, c);
        }
        best = std::move(next);
    }
    std::vector<Chord> out(static_cast<size_t>(parts));
    int at = int(std::max_element(best.begin(), best.end()) - best.begin());
    for (int s = parts - 1; s >= 0; --s) { out[size_t(s)] = choices[size_t(at)].chord; at = came[size_t(s)][size_t(at)]; }
    return out;
}

} // namespace halfstar::harmony
