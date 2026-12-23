// Someone who plays the guitar: the chord that is held is put under the fingers of a hand, on six
// strings, then struck in the rhythm of a style
#include "NoteEffectKit.h"

#include <array>
#include <bit>
#include <string>

namespace halfstar::notefx {

namespace {

constexpr int STRINGS = 6;
using Shape = std::array<int, STRINGS>;        // the key of each string, from the lowest; -1: not touched
constexpr Shape OPEN { 40, 45, 50, 55, 59, 64 };

// One letter for each sixteenth:
//   D d  a stroke down, loud or soft      U u  up, u only reaches the high strings
//   x    all the strings, muted            B b  the bass, or the next string
//   C    the high strings together, fingers A   the same with the bass
//   1-6  one string, 1 is the highest       .   nothing: what was struck still rings
struct Style { const char* name; const char* strokes; double rings; };      // rings: in sixteenths, 0: until the next stroke
constexpr Style STYLES[] = {
    { "Campfire", "D...D.u...U.d.u.", 0 },
    { "Pop", "D.d.D.u.D.d.D.u.", 0 },
    { "Slow ballad", "D.......d...u...", 0 },
    { "Rock", "D.d.D.d.D.d.D.du", 0 },
    { "Straight eighths", "D.D.D.D.D.D.D.D.", 1.7 },
    { "Gallop", "D.ddD.ddD.ddD.dd", 0.8 },
    { "Bass and chord", "B...d.u.b...d.u.", 0 },
    { "Country", "B.d.b.d.B.d.b.du", 1.8 },
    { "Reggae", "..U...U...U...U.", 0.7 },
    { "Funk", "D.xxu.xuD.xux.Ux", 0.9 },
    { "Disco", "..Dux.Du..Dux.Du", 0.9 },
    { "Rumba", "D..uxu.uD.xuxu.u", 1.2 },
    { "Bossa nova", "A..C..C.B..C..C.A.C..C..B..C..C.", 1.6 },
    { "Fingers, slow", "B.3.2.1.b.3.2.1.", 0 },
    { "Fingers, folk", "A.3.b.2.B.3.b.1.", 0 },
    { "Fingers, flowing", "B4321234b4321234", 0 },
    { "Fingers, trap", "A..3..2...1..2..", 0 },
    { "Waltz", "B...d...d...", 0 },
    { "Six eight", "B.3.2.1.2.3.", 0 },
};

// Where a hand would put its fingers. tones: a bit for each note of the scale of twelve; bass: the
// lowest one; neck: the fret around which the hand is
Shape underTheHand(unsigned tones, int bass, int neck) {
    Shape best;
    best.fill(-1);
    double highest = -1e9;
    for (int at = std::max(0, neck - 3); at <= std::min(9, neck + 3); ++at) {
        std::array<std::array<int, 6>, STRINGS> can;        // the frets of each string that give a note of the chord
        std::array<int, STRINGS> count {};
        for (size_t s = 0; s < STRINGS; ++s)
            for (int fret = 0; fret <= at + 3; ++fret)
                if ((fret == 0 ? at <= 4 : fret >= std::max(1, at)) && (tones >> ((OPEN[s] + fret) % 12) & 1) && count[s] < 6) can[s][size_t(count[s]++)] = fret;
        for (size_t low = 0; low < 4; ++low)
            for (int r = 0; r < count[low]; ++r) {
                if ((OPEN[low] + can[low][size_t(r)]) % 12 != bass) continue;
                std::array<int, STRINGS> pick {};
                while (true) {      // every way to finish it
                    Shape shape;
                    shape.fill(-1);
                    unsigned heard = 0;
                    int sounding = 0, fretted = 0, first = 99, last = 0, twice = 0;
                    for (size_t s = low; s < STRINGS; ++s) {
                        if (s > low && !count[s]) continue;
                        const int fret = s == low ? can[low][size_t(r)] : can[s][size_t(pick[s])];
                        shape[s] = OPEN[s] + fret;
                        heard |= 1u << (shape[s] % 12);
                        ++sounding;
                        if (fret) { ++fretted; first = std::min(first, fret); last = std::max(last, fret); }
                        for (size_t o = low; o < s; ++o) twice += shape[o] == shape[s];
                    }
                    int barred = 0;         // one finger lies on several strings
                    for (size_t s = low; s < STRINGS; ++s) barred += shape[s] == OPEN[s] + first;
                    const int fingers = fretted - std::max(0, barred - 1);
                    double score = -30.0 * std::popcount(tones & ~heard) + 1.6 * sounding - 1.1 * std::abs(at - neck) - 3 * twice - 0.4 * double(low);
                    if (fretted) score -= 0.5 * (last - first);
                    if (fretted && last - first > 3) score -= 20;
                    if (fingers > 4) score -= 12 * (fingers - 4);
                    if (score > highest) { highest = score; best = shape; }
                    size_t s = low + 1;
                    while (s < STRINGS && ++pick[s] >= std::max(1, count[s])) pick[s++] = 0;
                    if (s >= STRINGS) break;
                }
            }
    }
    // The same note on two strings is one key for a synthesizer
    for (size_t s = 1; s < STRINGS; ++s) for (size_t o = 0; o < s; ++o) if (best[s] >= 0 && best[s] == best[o]) best[s] = -1;
    return best;
}

class Guitarist : public NoteProcessor {
public:
    enum P { StyleOf, Speed, Swing, Shapes, Neck, Sweep, Accent, Loose, Length, Scratch };
    Guitarist() { m_keys.reserve(ROOM); m_strikes.reserve(ROOM); }

    void reset() override {
        m_keys.clear();
        m_strikes.clear();
        for (auto& s : m_strings) s.tag = -1;
        m_force = -1;
        m_count = 0;
        m_known = 0;
    }

    void process(const std::vector<NoteEvent>& in, std::vector<NoteEvent>& out, const std::vector<float>& p, const NoteClock& clock) override {
        if (clock.jumped && clock.playing != m_wasPlaying) m_origin = clock.playing ? 0 : clock.tick;
        m_wasPlaying = clock.playing;
        double at = clock.from;
        for (size_t i = 0; i < in.size();) {
            const int offset = in[i].offset;
            const double here = std::max(at, clock.tickOf(offset) - NoteClock::EARLY * clock.ticksPerSample);
            play(at, here, out, p, clock);
            at = here;
            const bool silent = m_keys.empty();
            bool added = false, live = false;
            for (; i < in.size() && in[i].offset == offset; ++i) {
                const NoteEvent& e = in[i];
                if (!e.on) { std::erase_if(m_keys, [&](const NoteEvent& k) { return k.voiceTag == e.voiceTag; }); continue; }
                if (m_keys.size() < ROOM) m_keys.push_back(e);
                added = true;
                live |= e.live;
            }
            const double now = clock.nowOf(offset);
            if (m_keys.empty()) {       // the hand left the strings
                m_strikes.clear();
                m_force = -1;
                for (auto& s : m_strings) s.until = std::min(s.until, now);
            } else if (added && (silent || !live)) {
                if (silent && !clock.playing) m_origin = clock.tickOf(offset);
                // A chord that comes between two strokes is heard at once. By hand, its keys do not go
                // down all together: they are waited for
                m_force = now + (live ? 0.025 * clock.ticksPerSecond : 0);
            }
        }
        play(at, clock.to, out, p, clock);
    }

private:
    static constexpr size_t ROOM = 64;
    struct Strike { double now, until; int string, key; float velocity; };
    struct String { int tag = -1, key = 0; double until = 0; };

    static const Style& style(const std::vector<float>& p) { return STYLES[std::clamp(size_t(p[StyleOf] + 0.5f), size_t(0), std::size(STYLES) - 1)]; }

    void play(double from, double to, std::vector<NoteEvent>& out, const std::vector<float>& p, const NoteClock& clock) {
        if (to <= from) return;
        if (!m_keys.empty()) {
            const Style& now = style(p);
            const int step = std::array { 48, 24, 12 }[size_t(std::clamp(int(p[Speed] + 0.5f), 0, 2))];
            const int length = int(std::char_traits<char>::length(now.strokes)), bar = std::max(1, clock.barTicks / step);
            const double swing = std::clamp(p[Swing], 0.f, 1.f) * 0.5 * step;
            for (double k = std::floor((from - m_origin - swing) / step); m_origin + k * step < to; ++k) {
                if (k < 0) continue;
                const auto n = (long long)(k);
                const double tick = m_origin + k * step + (n % 2 ? swing : 0);
                if (tick < from || tick >= to) continue;
                // A rhythm of several bars goes on; one that does not fit in the bar begins again with it
                const char c = now.strokes[length % bar == 0 ? n % length : n % bar % length];
                if (c == '.') continue;
                stroke(c, clock.toNow(tick), step, p, clock);
                m_force = -1;
            }
        }
        const double end = clock.toNow(to);
        if (m_force >= 0 && m_force < end) {
            const char* strokes = style(p).strokes;
            stroke(strokes[0] == 'A' || strokes[0] == 'B' ? 'A' : 'D', m_force, 24, p, clock);
            m_force = -1;
        }
        // The strings, in the order of time
        while (true) {
            const auto next = std::min_element(m_strikes.begin(), m_strikes.end(), [](const Strike& a, const Strike& b) { return a.now < b.now; });
            if (next == m_strikes.end() || next->now >= end) break;
            const Strike s = *next;
            m_strikes.erase(next);
            for (size_t i = 0; i < STRINGS; ++i) if (int(i) == s.string || m_strings[i].key == s.key) stop(m_strings[i], s.now, out, clock);
            NoteEvent e = m_keys.empty() ? NoteEvent {} : m_keys.front();
            e.offset = clock.sampleOfNow(s.now);
            e.on = true;
            e.key = s.key;
            e.velocity = s.velocity;
            e.slide = false;
            e.voiceTag = newTag();
            out.push_back(e);
            m_strings[size_t(s.string)] = { e.voiceTag, s.key, s.until };
        }
        for (auto& s : m_strings) if (s.tag >= 0 && s.until < end) stop(s, s.until, out, clock);
    }

    void stop(String& s, double now, std::vector<NoteEvent>& out, const NoteClock& clock) {
        if (s.tag < 0) return;
        out.push_back({ clock.sampleOfNow(std::max(clock.now, std::min(now, s.until))), false, s.key, 0.f, false, s.tag });
        s.tag = -1;
    }

    // The hand moves when the chord changes
    void look(const std::vector<float>& p) {
        unsigned tones = 0;
        size_t known = size_t(p[Shapes] + 0.5f) * 31 + size_t(p[Neck] + 0.5f);
        int bass = 127;
        m_velocity = 0;
        for (const NoteEvent& k : m_keys) {
            tones |= 1u << (k.key % 12);
            bass = std::min(bass, k.key);
            m_velocity = std::max(m_velocity, k.velocity);
            known = known * 131 + size_t(k.key) + 1;
        }
        if (known == m_known) return;
        m_known = known;
        m_shape.fill(-1);
        const int kind = int(p[Shapes] + 0.5f);
        if (kind == 0 && std::popcount(tones) > 1) m_shape = underTheHand(tones, bass % 12, int(p[Neck] + 0.5f));
        else if (kind == 1) {       // the root, its fifth, its octave
            const int root = 40 + (bass % 12 + 8) % 12;
            const auto has = [&](int above) { return tones >> ((root + above) % 12) & 1; };
            m_shape = { root, root + (has(7) ? 7 : has(6) ? 6 : has(8) ? 8 : 7), root + 12, -1, -1, -1 };
        } else {
            std::array<int, ROOM> keys;
            size_t n = 0;
            for (const NoteEvent& k : m_keys) if (std::find(keys.begin(), keys.begin() + long(n), k.key) == keys.begin() + long(n)) keys[n++] = k.key;
            std::sort(keys.begin(), keys.begin() + long(n));
            // The lowest, and as many of the highest as there are strings
            for (size_t i = 0; i < std::min(n, size_t(STRINGS)); ++i) m_shape[i] = i == 0 ? keys[0] : keys[n - std::min(n, size_t(STRINGS)) + i];
        }
    }

    void stroke(char c, double now, int step, const std::vector<float>& p, const NoteClock& clock) {
        look(p);
        std::array<int, STRINGS> touched;
        size_t count = 0;
        for (int s = 0; s < STRINGS; ++s) if (m_shape[size_t(s)] >= 0) touched[count++] = s;
        if (!count) return;
        const int draw = ++m_count * 16, pass = int(clock.pass);
        const double ms = 0.001 * clock.ticksPerSecond, loose = p[Loose];
        const bool soft = c == 'd' || c == 'u' || c == 'C' || c == 'b', scratch = c == 'x', up = c == 'U' || c == 'u' || (c == 'x' && m_count % 2);
        const bool fingers = c == 'A' || c == 'C' || c == 'B' || c == 'b' || (c >= '1' && c <= '6');
        const float loud = m_velocity * (soft ? 1 - 0.45f * p[Accent] : 1.f) * (scratch ? p[Scratch] : 1.f) * float(1 + 0.25 * loose * (chance(draw, pass) - 0.5));
        now += loose * 12 * ms * chance(draw + 1, pass);
        // Which strings
        size_t from = 0, to = count;
        if (c == 'u' || c == 'C' || c == 'x') from = count > 4 ? count - (c == 'C' ? 3 : 4) : std::min<size_t>(1, count - 1);
        if (c == 'B') to = 1;
        if (c == 'b') { from = std::min<size_t>(1, count - 1); to = from + 1; }
        if (c >= '1' && c <= '6') { from = count - std::min(count, size_t(c - '0')); to = from + 1; }
        const double rings = scratch ? 0.4 * step : style(p).rings > 0 && !(c >= '1' && c <= '6') ? style(p).rings * step * 2 * p[Length] : p[Length] >= 0.99f ? 1e9 : 32.0 * step * p[Length] * p[Length];
        // A stroke stops all that rang, a finger only its own string
        if (!fingers) for (auto& s : m_strings) s.until = std::min(s.until, now + (up ? 0 : double(count) * p[Sweep] * ms));
        for (size_t i = from; i < to; ++i) {
            if (c == 'A' && count > 4 && i > 0 && i < count - 3) continue;
            const size_t order = up ? to - 1 - i : i - from;
            const double late = fingers ? double(order) * 2 * ms * loose : double(order) * p[Sweep] * ms;
            if (m_strikes.size() >= ROOM) return;
            const float each = loud * float(1 - 0.1 * loose * chance(draw + 2 + int(i), pass)) * (up ? 0.92f : 1.f);
            m_strikes.push_back({ now + late, now + late + std::max(1.0, rings), touched[i], m_shape[size_t(touched[i])], std::clamp(each, 0.02f, 1.f) });
        }
    }

    std::vector<NoteEvent> m_keys;
    std::vector<Strike> m_strikes;
    std::array<String, STRINGS> m_strings {};
    Shape m_shape {};
    size_t m_known = 0;
    float m_velocity = 0;
    double m_origin = 0, m_force = -1;      // a stroke that the rhythm does not have, in NoteClock::now; below 0: none
    int m_count = 0;
    bool m_wasPlaying = false;
};

} // namespace

NoteEffectType guitarist() {
    const QString rhythm = QStringLiteral("Rhythm"), hand = QStringLiteral("Left hand"), strokes = QStringLiteral("Right hand");
    QStringList names;
    for (const Style& s : STYLES) names << QString::fromLatin1(s.name);
    return { QStringLiteral("guitarist"), QStringLiteral("Guitarist"), QStringLiteral("Plays the chord you hold as a guitar would: strummed or picked, in a style"), QStringLiteral("strings"), QStringLiteral("#c8553d"),
        {
            choice(rhythm, QStringLiteral("Style"), names, 0, QStringLiteral("The rhythm of the hand. The first ones are strummed, the ones with Fingers play the strings one after the other")),
            choice(rhythm, QStringLiteral("Speed"), { "Half", "Normal", "Double" }, 1, QStringLiteral("The same rhythm twice slower or twice faster")),
            percent(rhythm, QStringLiteral("Swing"), 0, 1, 0, QStringLiteral("Delays every other sixteenth")),
            choice(hand, QStringLiteral("Chords"), { "On the neck", "Power chords", "As played" }, 0, QStringLiteral("On the neck: the notes are put where fingers can reach them, on six strings. Power chords: root, fifth and octave. As played: your notes, unchanged")),
            whole(hand, QStringLiteral("Fret"), 0, 9, 0, QStringLiteral("Where the hand is: 0 for open chords, higher for barred ones, clearer and tighter")),
            millis(strokes, QStringLiteral("Sweep"), 60, 9, QStringLiteral("Time from one string to the next: a sharp hit, or a slow caress")),
            percent(strokes, QStringLiteral("Accent"), 0, 1, 0.6f, QStringLiteral("How much softer the weak strokes are")),
            percent(strokes, QStringLiteral("Loose"), 0, 1, 0.3f, QStringLiteral("A hand is never exactly on time, nor twice as loud: how much this one is human")),
            percent(strokes, QStringLiteral("Length"), 0.05f, 1, 0.5f, QStringLiteral("How long the strings ring in the styles that stop them, and all the way up, until the next stroke in the others")),
            percent(strokes, QStringLiteral("Scratch"), 0, 1, 0.45f, QStringLiteral("How loud the muted strokes of funk and rumba are")),
        },
        [] { return std::make_unique<Guitarist>(); } };
}

} // namespace halfstar::notefx
