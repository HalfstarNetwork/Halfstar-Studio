// Plays the keys that are held one after the other, in time with the song
#include "NoteEffectKit.h"

namespace halfstar::notefx {

namespace {

enum P { Order, Octaves, Repeat, Hold, Rate, Length, Swing, Restart, Hits, Steps, Accent, Every };
enum class OrderKind { Up, Down, UpDown, DownUp, Played, Inwards, Random, Chord };

class Arpeggiator : public NoteProcessor {
public:
    Arpeggiator() { for (auto* v : { &m_keys, &m_sorted }) v->reserve(ROOM); m_playing.reserve(ROOM); }

    void reset() override {
        m_keys.clear();
        m_playing.clear();
        m_beat = m_note = 0;
        m_last = -1;
    }

    void process(const std::vector<NoteEvent>& in, std::vector<NoteEvent>& out, const std::vector<float>& p, const NoteClock& clock) override {
        // Held by the song only: when it is stopped, a note that is clicked to hear it would play for ever
        const bool hold = p[Hold] >= 0.5f && !clock.ending && clock.playing;
        if (!hold && m_latched) std::erase_if(m_keys, [](const Key& k) { return !k.down; });
        m_latched = hold;
        // The song jumped: the grid goes on from where it is now
        if (clock.jumped) {
            m_first = -1e18;
            if (clock.playing != m_wasPlaying) m_origin = clock.playing ? 0 : clock.tick;
        }
        m_wasPlaying = clock.playing;

        double at = clock.from;
        for (size_t i = 0; i < in.size();) {
            const int offset = in[i].offset;
            const double here = std::max(at, clock.tickOf(offset) - NoteClock::EARLY * clock.ticksPerSample);
            play(at, here, out, p, clock);
            at = here;
            bool started = false, live = false;
            for (; i < in.size() && in[i].offset == offset; ++i) {
                const NoteEvent& e = in[i];
                if (e.on) {
                    if (hold && std::none_of(m_keys.begin(), m_keys.end(), [](const Key& k) { return k.down; })) { m_keys.clear(); started = true; }
                    started |= m_keys.empty();
                    if (m_keys.size() < ROOM) m_keys.push_back({ e, true });
                    live |= e.live;
                } else if (hold) {
                    for (Key& k : m_keys) if (k.e.voiceTag == e.voiceTag) k.down = false;
                } else {
                    std::erase_if(m_keys, [&](const Key& k) { return k.e.voiceTag == e.voiceTag; });
                }
            }
            if (m_keys.empty()) for (Playing& n : m_playing) n.until = std::min(n.until, clock.nowOf(offset));    // the hand left the keys
            if (started && !m_keys.empty()) begin(clock.tickOf(offset), live, offset, out, p, clock);
        }
        play(at, clock.to, out, p, clock);
    }

private:
    static constexpr size_t ROOM = 128;
    struct Key { NoteEvent e; bool down; };
    struct Playing { int tag, key; double until; };     // NoteClock::now

    // First keys after a silence. In a clip, the steps are counted from the note. By hand, nobody is
    // exactly on time: a little early waits for the grid, a little late plays at once and joins it
    void begin(double tick, bool live, int offset, std::vector<NoteEvent>& out, const std::vector<float>& p, const NoteClock& clock) {
        const int rate = rateTicks(p[Rate]);
        m_beat = m_note = 0;
        m_last = -1;
        if (!clock.playing) m_origin = tick;
        else if (p[Restart] >= 0.5f) {                  // with the song
            m_origin = 0;
            m_first = -1e18;
            if (!live) return;
            const double line = std::floor(tick / rate) * rate;
            if (tick - line > 0.5 * rate) return;
            m_first = line + 0.5 * rate;
            step(clock.nowOf(offset), offset, out, p);
            return;
        } else if (live) {
            const int grid = std::min(rate, TICKS_PER_STEP);
            m_origin = std::round(tick / grid) * grid;
        } else m_origin = std::round(tick);
        m_first = m_origin;
        if (m_origin > tick + clock.ticksPerSample) return;     // waits for its line
        m_first = m_origin + 0.5 * rate;
        step(clock.nowOf(offset), offset, out, p);
    }

    // The steps, and the ends of the notes, between two ticks of the song
    void play(double from, double to, std::vector<NoteEvent>& out, const std::vector<float>& p, const NoteClock& clock) {
        if (to <= from) return;
        const int rate = rateTicks(p[Rate]);
        const double swing = std::clamp(p[Swing], 0.f, 1.f) * 0.5 * rate;
        if (!m_keys.empty()) {
            for (double k = std::floor((from - m_origin - swing) / rate); m_origin + k * rate < to; ++k) {
                const double tick = m_origin + k * rate + (std::fmod(std::abs(k), 2) == 1 ? swing : 0);
                if (tick < from || tick >= to || tick < m_first) continue;
                release(clock.toNow(tick), out, clock);
                step(clock.toNow(tick), clock.sampleOf(tick), out, p);
            }
        }
        release(clock.toNow(to), out, clock);
    }

    void release(double until, std::vector<NoteEvent>& out, const NoteClock& clock) {
        std::erase_if(m_playing, [&](const Playing& n) {
            if (n.until > until) return false;
            out.push_back({ clock.sampleOfNow(n.until), false, n.key, 0.f, false, n.tag });
            return true;
        });
    }

    void start(const NoteEvent& e, int key, double now, int offset, std::vector<NoteEvent>& out, const std::vector<float>& p) {
        if (m_playing.size() >= ROOM) return;
        NoteEvent n = e;
        n.offset = offset;
        n.key = std::clamp(key, 0, 127);
        n.voiceTag = newTag();
        if (m_beat % std::max(2, int(p[Every])) != 0) n.velocity *= 1.f - 0.65f * std::clamp(p[Accent], 0.f, 1.f);
        out.push_back(n);
        m_playing.push_back({ n.voiceTag, n.key, now + std::max(1.0, double(p[Length]) * rateTicks(p[Rate])) });
    }

    void step(double now, int offset, std::vector<NoteEvent>& out, const std::vector<float>& p) {
        // The hits are spread as evenly as they can be: 3 of 8 is the tresillo, 5 of 8 the cinquillo
        const int steps = std::max(1, int(p[Steps])), hits = std::min(int(p[Hits]), steps);
        const bool hit = (m_beat % steps) * hits % steps < hits;
        if (hit) {
            sound(now, offset, out, p);
            ++m_note;
        }
        ++m_beat;
    }

    void sound(double now, int offset, std::vector<NoteEvent>& out, const std::vector<float>& p) {
        m_sorted.assign(m_keys.begin(), m_keys.end());
        const auto order = OrderKind(int(p[Order]));
        if (order != OrderKind::Played) std::stable_sort(m_sorted.begin(), m_sorted.end(), [](const Key& a, const Key& b) { return a.e.key < b.e.key; });
        const int keys = int(m_sorted.size()), octaves = std::max(1, int(p[Octaves])), count = keys * octaves;
        const int turn = m_note / std::max(1, int(p[Repeat]));
        const auto put = [&](int i) { start(m_sorted[size_t(i % keys)].e, m_sorted[size_t(i % keys)].e.key + 12 * (i / keys), now, offset, out, p); };
        const int back = std::max(1, 2 * count - 2), there = turn % back;       // up and down, without playing the ends twice
        const int upDown = there < count ? there : back - there;
        switch (order) {
        case OrderKind::Down: put(count - 1 - turn % count); break;
        case OrderKind::UpDown: put(upDown); break;
        case OrderKind::DownUp: put(count - 1 - upDown); break;
        case OrderKind::Inwards: { const int i = turn % count; put(i % 2 ? count - 1 - i / 2 : i / 2); break; }
        case OrderKind::Random: {
            // Never the same one twice in a row
            if (m_note % std::max(1, int(p[Repeat])) == 0) {
                const int others = std::max(1, m_last < 0 || m_last >= count ? count : count - 1);
                const int i = std::min(int(chance(turn) * float(others)), others - 1);
                m_last = others < count && i >= m_last ? i + 1 : i;
            }
            put(std::clamp(m_last, 0, count - 1));
            break;
        }
        case OrderKind::Chord: { const int octave = turn % octaves; for (int i = 0; i < keys; ++i) put(octave * keys + i); break; }
        default: put(turn % count); break;
        }
    }

    std::vector<Key> m_keys, m_sorted;
    std::vector<Playing> m_playing;
    double m_origin = 0;        // tick of the first step
    double m_first = -1e18;     // no step before this tick
    int m_last = -1;            // of the random order
    int m_beat = 0, m_note = 0; // steps, and those that were heard, since the keys went down
    bool m_latched = false, m_wasPlaying = false;
};

} // namespace

NoteEffectType arpeggiator() {
    const QString notes = QStringLiteral("Notes"), time = QStringLiteral("Time"), rhythm = QStringLiteral("Rhythm");
    return { QStringLiteral("arpeggiator"), QStringLiteral("Arpeggiator"), QStringLiteral("Plays the notes of a chord one after the other"), QStringLiteral("pattern"), QStringLiteral("#e0567a"),
        {
            choice(notes, QStringLiteral("Order"), { "Up", "Down", "Up and down", "Down and up", "As played", "Outside in", "Random", "Chords" }, 0, QStringLiteral("Which note comes next. Chords plays them all together, in rhythm")),
            whole(notes, QStringLiteral("Octaves"), 1, 4, 1, QStringLiteral("Goes on with the same notes higher up")),
            whole(notes, QStringLiteral("Repeat"), 1, 4, 1, QStringLiteral("How many times each note is played before the next one")),
            toggle(notes, QStringLiteral("Hold"), QStringLiteral("While the song plays, goes on when you let go of the keys, until you play others")),
            choice(time, QStringLiteral("Rate"), rateNames(), 9, QStringLiteral("Time between two notes")),
            percent(time, QStringLiteral("Length"), 0.05f, 2.f, 0.8f, QStringLiteral("Short and detached, or long enough to touch the next note")),
            percent(time, QStringLiteral("Swing"), 0, 1, 0, QStringLiteral("Delays every other note")),
            choice(time, QStringLiteral("Steps count from"), { "Each chord", "The song" }, 0, QStringLiteral("Each chord: begins again with it. The song: stays on the grid whatever you play")),
            whole(rhythm, QStringLiteral("Hits"), 1, 16, 16, QStringLiteral("How many of the steps are played, spread evenly. Try 3 of 8, or 5 of 16")),
            whole(rhythm, QStringLiteral("Of steps"), 1, 16, 16, QStringLiteral("Length of the rhythm")),
            percent(rhythm, QStringLiteral("Accent"), 0, 1, 0, QStringLiteral("Makes the notes between the accents softer")),
            whole(rhythm, QStringLiteral("Accent every"), 2, 8, 4, QStringLiteral("One loud note in how many")),
        },
        [] { return std::make_unique<Arpeggiator>(); } };
}

} // namespace halfstar::notefx
