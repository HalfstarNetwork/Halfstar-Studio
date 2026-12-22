// Chord, Scale and Strum: which notes are heard, and how a chord is struck
#include "NoteEffectKit.h"
#include "core/NoteEdits.h"

#include <array>

namespace halfstar::notefx {

namespace {

// ---------------------------------------------------------------------------
class Chord : public NoteProcessor {
public:
    enum P { Kind, Inversion, Open, Bass, Level };
    static constexpr int IN_KEY = 3;        // the first kinds follow the key of the song
    static const std::vector<std::vector<int>>& shapes() {
        static const std::vector<std::vector<int>> all { { 0, 12 }, { 0, 7, 12 }, { 0, 4, 7 }, { 0, 3, 7 }, { 0, 2, 7 }, { 0, 5, 7 }, { 0, 4, 7, 11 }, { 0, 3, 7, 10 }, { 0, 4, 7, 10 }, { 0, 4, 7, 11, 14 }, { 0, 3, 7, 10, 14 }, { 0, 3, 6 }, { 0, 4, 8 } };
        return all;
    }

    Chord() { m_notes.reserve(ROOM); }
    void reset() override { m_notes.clear(); }
    void process(const std::vector<NoteEvent>& in, std::vector<NoteEvent>& out, const std::vector<float>& p, const NoteClock& clock) override {
        for (const NoteEvent& e : in) {
            if (!e.on) {
                std::erase_if(m_notes, [&](const Added& n) {
                    if (n.from != e.voiceTag) return false;
                    out.push_back({ e.offset, false, n.key, 0.f, false, n.tag });
                    return true;
                });
                continue;
            }
            std::array<int, 8> keys {};
            const int count = build(e.key, p, clock, keys);
            for (int i = 0; i < count && m_notes.size() < ROOM; ++i) {
                if (keys[size_t(i)] < 0 || keys[size_t(i)] > 127) continue;
                NoteEvent n = e;
                n.key = keys[size_t(i)];
                n.voiceTag = newTag();
                if (n.key != e.key) n.velocity *= p[Level];
                m_notes.push_back({ e.voiceTag, n.voiceTag, n.key });
                out.push_back(n);
            }
        }
    }
private:
    static int build(int key, const std::vector<float>& p, const NoteClock& clock, std::array<int, 8>& keys) {
        const int kind = int(p[Kind]);
        int count = 0;
        if (kind < IN_KEY) {
            // Every other note of the scale: a triad, a seventh, a ninth. Without a key, C major
            const ScaleType scale = clock.scale == ScaleType::None ? ScaleType::Major : clock.scale;
            const int step = scale == ScaleType::MinorPentatonic ? 1 : 2;
            for (int i = 0; i < 3 + kind; ++i) keys[size_t(count++)] = i ? noteedits::step(key, i * step, clock.scaleRoot, scale) : key;
        } else {
            for (const int s : shapes()[size_t(std::min(kind - IN_KEY, int(shapes().size()) - 1))]) keys[size_t(count++)] = key + s;
        }
        for (int i = 0; i < std::min(int(p[Inversion]), count - 1); ++i) keys[size_t(i)] += 12;
        std::sort(keys.begin(), keys.begin() + count);
        if (p[Open] >= 0.5f && count > 2) keys[1] += 12;
        if (p[Bass] >= 0.5f) keys[size_t(count++)] = key - 12;
        return count;
    }
    static constexpr size_t ROOM = 512;
    struct Added { int from, tag, key; };
    std::vector<Added> m_notes;
};

// ---------------------------------------------------------------------------
class Scale : public NoteProcessor {
public:
    enum P { Root, Kind, Outside, Shift };
    enum { Nearest, Lower, Higher, Silent };
    void process(const std::vector<NoteEvent>& in, std::vector<NoteEvent>& out, const std::vector<float>& p, const NoteClock& clock) override {
        const int root = int(p[Root]) > 0 ? int(p[Root]) - 1 : clock.scaleRoot;
        const ScaleType scale = int(p[Kind]) > 0 ? ScaleType(int(p[Kind])) : clock.scale;
        for (NoteEvent e : in) {
            if (e.on) {
                if (!noteInScale(e.key, root, scale)) {
                    const int way = int(p[Outside]);
                    if (way == Silent) continue;
                    int key = e.key;
                    for (int d = 1; d < 12; ++d) {
                        if (way != Higher && noteInScale(e.key - d, root, scale)) { key = e.key - d; break; }
                        if (way != Lower && noteInScale(e.key + d, root, scale)) { key = e.key + d; break; }
                    }
                    e.key = key;
                }
                if (const int by = int(p[Shift])) e.key = noteedits::step(e.key, by, root, scale);
                if (e.key < 0 || e.key > 127) continue;
            }
            out.push_back(e);
        }
    }
};

// ---------------------------------------------------------------------------
class Strum : public NoteProcessor {
public:
    enum P { Speed, Way, Softer };
    enum { Up, Down, Alternate };
    Strum() { m_down.reserve(ROOM); m_chord.reserve(ROOM); }
    void reset() override { m_later.clear(); m_down.clear(); m_strums = 0; }
    void process(const std::vector<NoteEvent>& in, std::vector<NoteEvent>& out, const std::vector<float>& p, const NoteClock& clock) override {
        const double gap = p[Speed] * 0.001 * clock.ticksPerSecond;
        for (size_t i = 0; i < in.size();) {
            const int offset = in[i].offset;
            const double now = clock.nowOf(offset);
            m_chord.clear();
            for (; i < in.size() && in[i].offset == offset; ++i) {
                const NoteEvent& e = in[i];
                if (e.on) { m_chord.push_back(e); continue; }
                // Released as late as it was struck: every string rings as long
                const auto it = std::find_if(m_down.begin(), m_down.end(), [&](const Struck& d) { return d.tag == e.voiceTag; });
                m_later.add(now + (it != m_down.end() ? it->late : 0.0), e);
                if (it != m_down.end()) m_down.erase(it);
            }
            if (m_chord.empty()) continue;
            const bool down = int(p[Way]) == Down || (int(p[Way]) == Alternate && m_strums % 2);
            if (m_chord.size() > 1) ++m_strums;
            std::stable_sort(m_chord.begin(), m_chord.end(), [down](const NoteEvent& a, const NoteEvent& b) { return down ? a.key > b.key : a.key < b.key; });
            for (size_t k = 0; k < m_chord.size(); ++k) {
                NoteEvent e = m_chord[k];
                e.velocity *= 1.f - p[Softer] * float(k) / float(m_chord.size());
                const double late = gap * double(k);
                if (m_down.size() < ROOM) m_down.push_back({ e.voiceTag, late });
                m_later.add(now + late, e);
            }
        }
        m_later.flush(out, clock);
    }
private:
    static constexpr size_t ROOM = 256;
    struct Struck { int tag; double late; };
    std::vector<Struck> m_down;
    std::vector<NoteEvent> m_chord;
    Later m_later;
    int m_strums = 0;
};

QStringList keyNames(const QString& first) { return { first, "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }; }

} // namespace

NoteEffectType chord() {
    const QString group = QStringLiteral("Chord"), voicing = QStringLiteral("Voicing");
    return { QStringLiteral("chord"), QStringLiteral("Chord"), QStringLiteral("Plays a whole chord with one key"), QStringLiteral("chord"), QStringLiteral("#8f66cc"),
        {
            choice(group, QStringLiteral("Chord"), { "In the key", "In the key, seventh", "In the key, ninth", "Octave", "Power chord", "Major", "Minor", "Sus 2", "Sus 4", "Major 7", "Minor 7", "Seventh", "Major 9", "Minor 9", "Diminished", "Augmented" }, 0,
                   QStringLiteral("In the key: made of the notes of the song's scale, so that it always fits. Without a scale, that of C major")),
            whole(voicing, QStringLiteral("Inversion"), 0, 3, 0, QStringLiteral("Moves the lowest notes an octave up: chords that follow each other stay close")),
            toggle(voicing, QStringLiteral("Open"), QStringLiteral("Spreads the chord: its second note goes an octave higher")),
            toggle(voicing, QStringLiteral("Bass note"), QStringLiteral("Adds the key an octave below")),
            percent(group, QStringLiteral("Added notes"), 0.1f, 1.f, 0.9f, QStringLiteral("How loud the other notes are, against the one you play")),
        },
        [] { return std::make_unique<Chord>(); } };
}

NoteEffectType scale() {
    const QString group = QStringLiteral("Scale"), move = QStringLiteral("Move");
    QStringList kinds { "Of the song" };
    for (int i = 1; i < int(ScaleType::Count); ++i) kinds << scaleName(ScaleType(i));
    return { QStringLiteral("scale"), QStringLiteral("Scale"), QStringLiteral("No wrong notes: every key lands in the scale"), QStringLiteral("tune"), QStringLiteral("#3f9fbf"),
        {
            choice(group, QStringLiteral("Key"), keyNames(QStringLiteral("Of the song")), 0, QStringLiteral("The note the scale begins on")),
            choice(group, QStringLiteral("Scale"), kinds, 0, QStringLiteral("The notes that are allowed")),
            choice(group, QStringLiteral("Other notes"), { "Nearest", "Lower", "Higher", "Silent" }, 0, QStringLiteral("Where the notes that are not in the scale go")),
            whole(move, QStringLiteral("Steps"), -14, 14, 0, QStringLiteral("Moves everything by some notes of the scale: 2 is a third, 7 is an octave")),
        },
        [] { return std::make_unique<Scale>(); } };
}

NoteEffectType strum() {
    const QString group = QStringLiteral("Strum");
    return { QStringLiteral("strum"), QStringLiteral("Strum"), QStringLiteral("The notes of a chord follow each other quickly, as on a guitar"), QStringLiteral("strings"), QStringLiteral("#c98b3a"),
        {
            millis(group, QStringLiteral("Between strings"), 120, 18, QStringLiteral("Time from one note to the next")),
            choice(group, QStringLiteral("Direction"), { "Up", "Down", "Alternate" }, 0, QStringLiteral("From the lowest note, from the highest one, or one after the other")),
            percent(group, QStringLiteral("Softer"), 0, 0.8f, 0.2f, QStringLiteral("The last strings are softer than the first")),
        },
        [] { return std::make_unique<Strum>(); } };
}

} // namespace halfstar::notefx
