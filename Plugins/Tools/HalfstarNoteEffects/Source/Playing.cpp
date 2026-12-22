// Echo, Velocity, Humanize and Key range: how the notes are played
#include "NoteEffectKit.h"

namespace halfstar::notefx {

namespace {

class Echo : public NoteProcessor {
public:
    enum P { Time, Repeats, Fade, Pitch, InKey };
    Echo() { m_notes.reserve(ROOM); }
    void reset() override { m_later.clear(); m_notes.clear(); }
    void process(const std::vector<NoteEvent>& in, std::vector<NoteEvent>& out, const std::vector<float>& p, const NoteClock& clock) override {
        for (const NoteEvent& e : in) {
            out.push_back(e);
            const double now = clock.nowOf(e.offset);
            if (!e.on) {
                std::erase_if(m_notes, [&](const Repeat& r) {
                    if (r.from != e.voiceTag) return false;
                    m_later.add(now + r.late, { 0, false, r.key, 0.f, false, r.tag });
                    return true;
                });
                continue;
            }
            NoteEvent n = e;
            for (int i = 1; i <= int(p[Repeats]) && m_notes.size() < ROOM; ++i) {
                n.velocity *= p[Fade];
                n.key = e.key + i * int(p[Pitch]);
                if (n.velocity < 0.02f || n.key < 0 || n.key > 127) break;
                if (p[InKey] >= 0.5f) while (n.key > 0 && !noteInScale(n.key, clock.scaleRoot, clock.scale)) --n.key;
                n.voiceTag = newTag();
                const double late = double(i) * rateTicks(p[Time]);
                m_notes.push_back({ e.voiceTag, n.voiceTag, n.key, late });
                m_later.add(now + late, n);
            }
        }
        m_later.flush(out, clock);
    }
private:
    static constexpr size_t ROOM = 512;
    struct Repeat { int from, tag, key; double late; };
    std::vector<Repeat> m_notes;
    Later m_later;
};

// ---------------------------------------------------------------------------
class Velocity : public NoteProcessor {
public:
    enum P { Dynamics, Louder, Random, Min, Max };
    void reset() override { m_count = 0; }
    void process(const std::vector<NoteEvent>& in, std::vector<NoteEvent>& out, const std::vector<float>& p, const NoteClock& clock) override {
        constexpr float MIDDLE = 0.75f;
        for (NoteEvent e : in) {
            if (e.on) {
                const float v = MIDDLE + (e.velocity - MIDDLE) * p[Dynamics] + p[Louder] + (chance(++m_count, int(clock.pass)) - 0.5f) * 2 * p[Random];
                e.velocity = std::clamp(v, std::min(p[Min], p[Max]), std::max(p[Min], p[Max]));
            }
            out.push_back(e);
        }
    }
private:
    int m_count = 0;
};

// ---------------------------------------------------------------------------
class Humanize : public NoteProcessor {
public:
    enum P { Late, Force, Chance };
    Humanize() { m_down.reserve(ROOM); }
    void reset() override { m_later.clear(); m_down.clear(); m_count = 0; }
    void process(const std::vector<NoteEvent>& in, std::vector<NoteEvent>& out, const std::vector<float>& p, const NoteClock& clock) override {
        for (NoteEvent e : in) {
            const double now = clock.nowOf(e.offset);
            if (!e.on) {
                const auto it = std::find_if(m_down.begin(), m_down.end(), [&](const Down& d) { return d.tag == e.voiceTag; });
                if (it == m_down.end()) continue;       // it was left out
                m_later.add(now + it->late, e);
                m_down.erase(it);
                continue;
            }
            const int draw = 3 * ++m_count, pass = int(clock.pass);
            if (chance(draw, pass) >= p[Chance] || m_down.size() >= ROOM) continue;
            const double late = chance(draw + 1, pass) * p[Late] * 0.001 * clock.ticksPerSecond;
            e.velocity = std::clamp(e.velocity * (1.f + (chance(draw + 2, pass) - 0.5f) * 2 * p[Force]), 0.03f, 1.f);
            m_down.push_back({ e.voiceTag, late });
            m_later.add(now + late, e);
        }
        m_later.flush(out, clock);
    }
private:
    static constexpr size_t ROOM = 256;
    struct Down { int tag; double late; };
    std::vector<Down> m_down;
    Later m_later;
    int m_count = 0;
};

// ---------------------------------------------------------------------------
class KeyRange : public NoteProcessor {
public:
    enum P { Lowest, Highest, Softest, Loudest, Shift };
    void process(const std::vector<NoteEvent>& in, std::vector<NoteEvent>& out, const std::vector<float>& p, const NoteClock&) override {
        for (NoteEvent e : in) {
            if (e.on) {
                if (e.key < int(p[Lowest]) || e.key > int(p[Highest]) || e.velocity < p[Softest] || e.velocity > p[Loudest]) continue;
                e.key += int(p[Shift]);
                if (e.key < 0 || e.key > 127) continue;
            }
            out.push_back(e);
        }
    }
};

} // namespace

NoteEffectType echo() {
    const QString group = QStringLiteral("Echo"), pitch = QStringLiteral("Pitch");
    return { QStringLiteral("echo"), QStringLiteral("Note echo"), QStringLiteral("Repeats each note, softer and softer, higher or lower"), QStringLiteral("delay"), QStringLiteral("#4f8fd8"),
        {
            choice(group, QStringLiteral("Time"), rateNames(), 5, QStringLiteral("Time between two repeats")),
            whole(group, QStringLiteral("Repeats"), 1, 12, 3, QStringLiteral("How many times each note comes back")),
            percent(group, QStringLiteral("Fade"), 0.1f, 1.f, 0.65f, QStringLiteral("How loud each repeat is against the one before")),
            whole(pitch, QStringLiteral("Climb"), -12, 12, 0, QStringLiteral("Each repeat is that much higher than the one before, or lower"), QStringLiteral("st")),
            toggle(pitch, QStringLiteral("In the key"), QStringLiteral("The repeats stay in the scale of the song")),
        },
        [] { return std::make_unique<Echo>(); } };
}

NoteEffectType velocity() {
    const QString group = QStringLiteral("Velocity"), limits = QStringLiteral("Limits");
    return { QStringLiteral("velocity"), QStringLiteral("Velocity"), QStringLiteral("Evens out how hard the notes are played, or exaggerates it"), QStringLiteral("compress"), QStringLiteral("#55a868"),
        {
            percent(group, QStringLiteral("Dynamics"), 0, 2, 1, QStringLiteral("100 % leaves the notes as they are played, 0 % makes them all as loud, more makes them more different")),
            percent(group, QStringLiteral("Louder"), -0.5f, 0.5f, 0, QStringLiteral("All the notes harder, or softer")),
            percent(group, QStringLiteral("Random"), 0, 0.5f, 0, QStringLiteral("A little louder or softer each time, by chance")),
            percent(limits, QStringLiteral("At least"), 0.01f, 1, 0.01f, QStringLiteral("No note is softer than this")),
            percent(limits, QStringLiteral("At most"), 0.01f, 1, 1, QStringLiteral("No note is louder than this")),
        },
        [] { return std::make_unique<Velocity>(); } };
}

NoteEffectType humanize() {
    const QString group = QStringLiteral("Humanize");
    return { QStringLiteral("humanize"), QStringLiteral("Humanize"), QStringLiteral("Notes that are never twice the same, as when somebody plays"), QStringLiteral("dice"), QStringLiteral("#b86fb0"),
        {
            millis(group, QStringLiteral("Late"), 60, 12, QStringLiteral("Each note comes a little late, up to this")),
            percent(group, QStringLiteral("Touch"), 0, 0.8f, 0.15f, QStringLiteral("How much softer or louder a note can be")),
            percent(group, QStringLiteral("Chance"), 0.05f, 1, 1, QStringLiteral("How many of the notes are played: lower leaves some out, never the same ones")),
        },
        [] { return std::make_unique<Humanize>(); } };
}

NoteEffectType keyRange() {
    const QString keys = QStringLiteral("Keys"), force = QStringLiteral("Velocity");
    return { QStringLiteral("range"), QStringLiteral("Key range"), QStringLiteral("Lets only a part of the keyboard through: two instruments share one melody"), QStringLiteral("piano"), QStringLiteral("#7a8794"),
        {
            whole(keys, QStringLiteral("Lowest key"), 0, 127, 0, QStringLiteral("Lower keys are not played"), QStringLiteral("key")),
            whole(keys, QStringLiteral("Highest key"), 0, 127, 127, QStringLiteral("Higher keys are not played"), QStringLiteral("key")),
            percent(force, QStringLiteral("Softest"), 0, 1, 0, QStringLiteral("Softer notes are not played")),
            percent(force, QStringLiteral("Loudest"), 0, 1, 1, QStringLiteral("Louder notes are not played: another track can take them")),
            whole(keys, QStringLiteral("Transpose"), -36, 36, 0, QStringLiteral("Moves what goes through, in semitones: 12 is an octave"), QStringLiteral("st")),
        },
        [] { return std::make_unique<KeyRange>(); } };
}

} // namespace halfstar::notefx
