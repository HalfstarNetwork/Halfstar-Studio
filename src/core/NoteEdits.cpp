#include "NoteEdits.h"

#include <algorithm>
#include <map>

namespace halfstar::noteedits {

static bool has(const std::set<int>& picked, size_t i) { return picked.empty() || picked.count(int(i)); }

bool split(std::vector<Note>& notes, const std::set<int>& picked, int tick) {
    const size_t count = notes.size();
    for (size_t i = 0; i < count; ++i) {
        const Note n = notes[i];
        if (!has(picked, i) || tick <= n.start || tick >= n.start + n.length) continue;
        Note second = n;
        second.start = tick;
        second.length = n.start + n.length - tick;
        second.slide = false;
        notes[i].length = tick - n.start;
        notes.push_back(second);
    }
    return notes.size() > count;
}

std::set<int> join(std::vector<Note>& notes, const std::set<int>& picked) {
    std::map<int, std::vector<int>> keys;
    for (size_t i = 0; i < notes.size(); ++i) if (has(picked, i)) keys[notes[i].key].push_back(int(i));
    std::set<int> gone;
    for (auto& [key, list] : keys) {
        if (list.size() < 2) continue;
        const int first = *std::min_element(list.begin(), list.end(), [&](int a, int b) { return notes[size_t(a)].start < notes[size_t(b)].start; });
        int end = 0;
        for (const int i : list) {
            end = std::max(end, notes[size_t(i)].start + notes[size_t(i)].length);
            if (i != first) gone.insert(i);
        }
        notes[size_t(first)].length = end - notes[size_t(first)].start;
    }
    if (gone.empty()) return {};
    std::vector<Note> kept;
    std::set<int> now;
    for (size_t i = 0; i < notes.size(); ++i) {
        if (gone.count(int(i))) continue;
        if (has(picked, i)) now.insert(int(kept.size()));
        kept.push_back(notes[i]);
    }
    notes = std::move(kept);
    return now;
}

void toggleMute(std::vector<Note>& notes, const std::set<int>& picked) {
    bool silent = true;
    for (size_t i = 0; i < notes.size(); ++i) if (has(picked, i)) silent &= notes[i].mute;
    for (size_t i = 0; i < notes.size(); ++i) if (has(picked, i)) notes[i].mute = !silent;
}

int step(int key, int by, int root, ScaleType scale) {
    if (scale == ScaleType::None) return std::clamp(key + by, 0, 127);
    const int way = by < 0 ? -1 : 1;
    for (int left = std::abs(by); left > 0; --left) {
        int next = key + way;
        while (next >= 0 && next <= 127 && !noteInScale(next, root, scale)) next += way;
        if (next < 0 || next > 127) break;
        key = next;
    }
    return key;
}

int stepsBetween(int from, int to, int root, ScaleType scale) {
    if (scale == ScaleType::None) return to - from;
    int count = 0;
    for (int k = std::min(from, to) + 1; k <= std::max(from, to); ++k) count += noteInScale(k, root, scale);
    // Going down, the first key that is met is the one below
    if (to < from) { count = 0; for (int k = to; k < from; ++k) count -= noteInScale(k, root, scale); }
    return count;
}

// ---------------------------------------------------------------------------
// Names of chords
// ---------------------------------------------------------------------------
QString panText(float pan) {
    const int percent = int(std::lround(std::abs(pan) * 100));
    return !percent ? QStringLiteral("In the middle") : pan < 0 ? QStringLiteral("%1 % left").arg(percent) : QStringLiteral("%1 % right").arg(percent);
}
QString fineText(float cents) {
    const int many = int(std::lround(std::abs(cents)));
    return !many ? QStringLiteral("In tune with its key") : cents < 0 ? QStringLiteral("%1 cents lower").arg(many) : QStringLiteral("%1 cents higher").arg(many);
}

QString chordName(const std::vector<int>& keys) {
    if (keys.empty()) return {};
    static const std::map<int, const char*> names = [] {
        std::map<int, const char*> m;
        const std::pair<std::vector<int>, const char*> list[] = {
            { { 0, 4, 7 }, "" }, { { 0, 3, 7 }, "m" }, { { 0, 3, 6 }, "dim" }, { { 0, 4, 8 }, "aug" }, { { 0, 2, 7 }, "sus2" }, { { 0, 5, 7 }, "sus4" },
            { { 0, 4, 7, 10 }, "7" }, { { 0, 4, 10 }, "7" }, { { 0, 4, 7, 11 }, "maj7" }, { { 0, 4, 11 }, "maj7" }, { { 0, 3, 7, 10 }, "m7" }, { { 0, 3, 10 }, "m7" },
            { { 0, 3, 7, 11 }, "m(maj7)" }, { { 0, 3, 6, 10 }, "m7b5" }, { { 0, 3, 6, 9 }, "dim7" }, { { 0, 5, 7, 10 }, "7sus4" }, { { 0, 4, 8, 10 }, "7#5" },
            { { 0, 4, 7, 9 }, "6" }, { { 0, 3, 7, 9 }, "m6" }, { { 0, 2, 4, 7 }, "add9" }, { { 0, 2, 3, 7 }, "m(add9)" }, { { 0, 2, 4, 7, 9 }, "6/9" },
            { { 0, 2, 4, 7, 10 }, "9" }, { { 0, 2, 4, 10 }, "9" }, { { 0, 2, 4, 7, 11 }, "maj9" }, { { 0, 2, 4, 11 }, "maj9" }, { { 0, 2, 3, 7, 10 }, "m9" }, { { 0, 2, 3, 10 }, "m9" },
            { { 0, 1, 4, 7, 10 }, "7b9" }, { { 0, 3, 4, 7, 10 }, "7#9" }, { { 0, 2, 5, 7, 10 }, "9sus4" }, { { 0, 3, 5, 7, 10 }, "m11" }, { { 0, 2, 3, 5, 7, 10 }, "m11" }, { { 0, 2, 4, 7, 9, 10 }, "13" }, { { 0, 4, 7, 9, 10 }, "13" },
        };
        for (const auto& [notes, name] : list) {
            int bits = 0;
            for (const int n : notes) bits |= 1 << n;
            m[bits] = name;
        }
        return m;
    }();
    const int bass = *std::min_element(keys.begin(), keys.end()) % 12;
    const auto letter = [](int pitch) { return noteName(pitch).chopped(1); };
    // From the lowest note first: C6 rather than Am7/C, when C is below
    for (int i = 0; i < 12; ++i) {
        const int root = (bass + i) % 12;
        int bits = 0;
        for (const int k : keys) bits |= 1 << ((k % 12 - root + 12) % 12);
        if (!(bits & 1)) continue;
        if (const auto it = names.find(bits); it != names.end())
            return letter(root) + QLatin1String(it->second) + (i ? QStringLiteral("/") + letter(bass) : QString());
    }
    return {};
}

std::vector<ChordSpan> chords(const std::vector<Note>& notes, int length) {
    std::set<int> edges { 0, length };
    for (const Note& n : notes) {
        if (n.mute || n.start >= length) continue;
        edges.insert(std::max(0, n.start));
        edges.insert(std::clamp(n.start + n.length, 0, length));
    }
    std::vector<ChordSpan> out;
    for (auto it = edges.begin(); std::next(it) != edges.end(); ++it) {
        const int from = *it, to = *std::next(it);
        if (to - from < TICKS_PER_STEP / 2) continue;       // strummed or played a little unevenly
        std::vector<int> keys;
        for (const Note& n : notes) if (!n.mute && n.start <= from && n.start + n.length >= to) keys.push_back(n.key);
        const QString name = chordName(keys);
        if (name.isEmpty()) continue;
        if (!out.empty() && out.back().name == name && from - out.back().end < TICKS_PER_STEP) out.back().end = to;
        else out.push_back({ from, to, name });
    }
    return out;
}

std::vector<ChordSpan> harmony(const std::vector<Note>& notes, int bars, int barTicks) {
    auto spans = chords(notes, bars * barTicks);
    // All the notes of a bar together, or each half
    for (int bar = 0; bar < bars; ++bar) {
        const int begin = bar * barTicks, end = begin + barTicks;
        if (std::any_of(spans.begin(), spans.end(), [&](const ChordSpan& c) { return c.start < end && c.end > begin; })) continue;
        const auto name = [&](int from, int to) {
            std::vector<int> keys;
            for (const Note& n : notes) if (!n.mute && n.start < to && n.start + n.length > from) keys.push_back(n.key);
            const QString found = chordName(keys);
            if (!found.isEmpty()) spans.push_back({ from, to, found });
            return !found.isEmpty();
        };
        if (!name(begin, end)) { name(begin, (begin + end) / 2); name((begin + end) / 2, end); }
    }
    std::sort(spans.begin(), spans.end(), [](const ChordSpan& a, const ChordSpan& b) { return a.start < b.start; });
    return spans;
}

// ---------------------------------------------------------------------------
// Bars of another length
// ---------------------------------------------------------------------------
static std::vector<Note> rebar(const std::vector<Note>& notes, int from, int to) {
    if (from == to) return notes;
    const auto at = [&](int tick) { return tick / from * to + std::min(tick % from, to); };
    std::vector<Note> out;
    for (const Note& n : notes) {
        const int in = n.start % from;
        if (in >= to) continue;
        Note m = n;
        m.start = at(n.start);
        const int end = n.start + n.length;
        // a note held to the end of its bar still is
        m.length = std::max(1, (end % from == 0 ? end / from * to : at(end)) - m.start);
        out.push_back(m);
        if (in < to - from && n.length <= PPQ) {
            m.start += from;
            m.length = std::min(n.length, to - from - in);
            out.push_back(m);
        }
    }
    return out;
}

std::vector<Note> fromFour(const std::vector<Note>& notes, int barTicks) { return rebar(notes, TICKS_PER_BAR, barTicks); }
std::vector<Note> toFour(const std::vector<Note>& notes, int barTicks) { return rebar(notes, barTicks, TICKS_PER_BAR); }

} // namespace halfstar::noteedits
