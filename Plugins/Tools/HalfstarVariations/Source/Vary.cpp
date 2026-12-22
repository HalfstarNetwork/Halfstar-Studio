#include "Vary.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <random>

namespace halfstar::variations {

namespace {

constexpr int STEP = TICKS_PER_STEP;

struct Writer {
    const Music& music;
    std::minstd_rand random;
    std::vector<Note> notes;
    std::array<bool, 12> allowed {};

    int draw(int n) { return int((random() >> 4) % unsigned(std::max(1, n))); }

    // How much a place counts: 5 the first beat of a bar, 3 a beat, 1 a sixteenth note, 0 elsewhere
    int weight(int tick) const {
        const int at = (tick + STEP / 2) / STEP * STEP % music.barTicks;
        if (at == 0) return 5;
        if (at % PPQ == 0) return at * 2 == music.barTicks ? 4 : 3;
        return at % (PPQ / 2) == 0 ? 2 : 1;
    }
    bool free(int start, int key, const Note* but = nullptr) const {
        return std::none_of(notes.begin(), notes.end(), [&](const Note& n) { return &n != but && n.key == key && std::abs(n.start - start) < STEP / 2; });
    }
    // The next key that can be used, up or down
    int move(int key, int by) const {
        for (int left = std::abs(by), k = key; k > 0 && k < 127;) {
            k += by > 0 ? 1 : -1;
            if (allowed[size_t(k % 12)] && --left == 0) return k;
        }
        return key;
    }
    // On a strong place, a note is one of the chord that is heard there
    bool fits(int key, int start) const {
        if (weight(start) < 3) return true;
        bool chord = false;
        for (const Note& n : music.around) {
            if (n.mute || n.start > start + STEP / 2 || n.start + n.length <= start) continue;
            if (n.key % 12 == key % 12) return true;
            chord = true;
        }
        return !chord;
    }
    void leaveRoom(Note& n) const { n.length = std::clamp(n.length, 1, std::max(1, music.length - n.start)); }

    // --- Melodies and chords: each returns whether something changed ---
    // Another note of the scale, close to the one that was there. In a chord, the highest one moves: the ear follows it
    bool step(size_t i) {
        Note& n = notes[i];
        for (const Note& o : notes) if (&o != &n && o.start == n.start && o.key > n.key) return false;
        const int way = draw(2) ? 1 : -1;
        for (const int by : { way, -way, 2 * way, -2 * way }) {
            const int key = move(n.key, by);
            if (key != n.key && fits(key, n.start) && free(n.start, key, &n)) { n.key = key; return true; }
        }
        return false;
    }
    // Two shorter notes, the second one goes elsewhere or stays
    bool split(size_t i) {
        if (notes[i].length < 2 * STEP || notes.size() > 2000) return false;
        Note second = notes[i];
        const int half = std::max(STEP, notes[i].length / 2 / STEP * STEP);
        second.start += half;
        second.length -= half;
        second.velocity *= 0.85f;
        second.slide = false;
        if (draw(3)) second.key = move(second.key, draw(2) ? 1 : -1);
        if (second.start >= music.length || !fits(second.key, second.start) || !free(second.start, second.key)) return false;
        notes[i].length = half;
        leaveRoom(second);
        notes.push_back(second);
        return true;
    }
    // A little sooner or later
    bool shift(size_t i, int by) {
        Note& n = notes[i];
        const int to = n.start + (draw(2) ? by : -by);
        if (to < 0 || to >= music.length || weight(n.start) >= 4 || !free(to, n.key, &n) || !fits(n.key, to)) return false;
        n.start = to;
        leaveRoom(n);
        return true;
    }
    bool drop(size_t i) {
        if (weight(notes[i].start) >= 3 || notes.size() < 3) return false;
        notes.erase(notes.begin() + std::ptrdiff_t(i));
        return true;
    }
    // --- Drums ---
    // A soft hit next to a louder one
    bool ghost(size_t i) {
        Note n = notes[i];
        n.start += draw(2) ? STEP : -STEP;
        if (n.start < 0 || n.start >= music.length || weight(n.start) >= 3 || !free(n.start, n.key) || notes.size() > 2000) return false;
        n.velocity = std::clamp(n.velocity * 0.45f, 0.1f, 0.5f);
        n.roll = 1;
        leaveRoom(n);
        notes.push_back(n);
        return true;
    }
    bool roll(size_t i) {
        Note& n = notes[i];
        if (n.roll > 1 || weight(n.start) >= 3) return false;
        n.roll = 2 + draw(2);
        return true;
    }

    bool change(size_t i) {
        // What carries the music stays: the first note of a bar, the beats of the drums
        if (weight(notes[i].start) >= (music.drums ? 3 : 5) && !(music.drums && draw(4) == 0)) return false;
        const int what = draw(10);
        if (music.drums) return what < 4 ? ghost(i) : what < 6 ? drop(i) : what < 8 ? shift(i, STEP) : roll(i);
        return what < 5 ? step(i) : what < 7 ? split(i) : what < 9 ? shift(i, notes[i].length >= 2 * STEP ? 2 * STEP : STEP) : drop(i);
    }
};

} // namespace

std::vector<Note> vary(const std::vector<Note>& all, const Music& music, float amount, unsigned seed) {
    std::vector<Note> aside, own;
    for (const Note& n : all) (n.start >= music.length || n.mute ? aside : own).push_back(n);
    if (own.empty() || amount <= 0) return all;
    const auto order = [](const Note& a, const Note& b) { return a.start != b.start ? a.start < b.start : a.key < b.key; };
    std::sort(own.begin(), own.end(), order);
    Writer w { music, std::minstd_rand(seed * 7919u + 1), own };
    for (int k = 0; k < 12; ++k) w.allowed[size_t(k)] = music.scale != ScaleType::None && noteInScale(k, music.root, music.scale);
    if (music.scale == ScaleType::None) for (const auto& list : { own, music.around }) for (const Note& n : list) w.allowed[size_t(((n.key % 12) + 12) % 12)] = true;

    const int wanted = std::max(1, int(std::lround(std::clamp(amount, 0.f, 1.f) * 0.5f * float(own.size()))));
    // The end of a phrase changes more than its beginning
    for (int done = 0, tries = 0; done < wanted && tries < wanted * 12 + 40; ++tries) {
        const size_t a = size_t(w.draw(int(w.notes.size()))), b = size_t(w.draw(int(w.notes.size())));
        done += w.change(w.notes[a].start > w.notes[b].start ? a : b);
    }
    // A note does not go over the next one of the same key
    std::sort(w.notes.begin(), w.notes.end(), order);
    for (size_t i = 0; i < w.notes.size(); ++i)
        for (size_t j = i + 1; j < w.notes.size(); ++j)
            if (w.notes[j].key == w.notes[i].key && w.notes[j].start > w.notes[i].start) { w.notes[i].length = std::min(w.notes[i].length, w.notes[j].start - w.notes[i].start); break; }
    w.notes.insert(w.notes.end(), aside.begin(), aside.end());
    return w.notes;
}

} // namespace halfstar::variations
