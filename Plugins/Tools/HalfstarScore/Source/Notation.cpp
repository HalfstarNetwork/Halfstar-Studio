// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#include "Notation.h"
#include "core/Extensions.h"
#include "core/NoteEdits.h"
#include "core/Pads.h"

#include <QHash>
#include <algorithm>
#include <cmath>
#include <map>

namespace halfstar::score {

// ---------------------------------------------------------------------------
// Names of the notes
// ---------------------------------------------------------------------------
int keySignature(int root, ScaleType scale) {
    // Fifths from C of the major key with the same notes
    static const int major[12] = { 0, -5, 2, -3, 4, -1, 6, 1, -4, 3, -2, 5 };
    int home = root;
    switch (scale) {
    case ScaleType::None: return 0;
    case ScaleType::Major: break;
    case ScaleType::Dorian: home = root + 10; break;
    case ScaleType::Phrygian: home = root + 8; break;
    default: home = root + 3; break;        // minor scales
    }
    return major[((home % 12) + 12) % 12];
}

const std::vector<Reader>& readers() {
    static const std::vector<Reader> all = {
        { "What is heard", 0 }, { "B\u266d: clarinet, trumpet, soprano saxophone", 2 }, { "A: clarinet in A", 3 }, { "F: horn, English horn", 7 }, { "E\u266d: alto saxophone", 9 },
        { "B\u266d: tenor saxophone, bass clarinet", 14 }, { "E\u266d: baritone saxophone", 21 }, { "An octave higher: guitar, double bass", 12 }, { "An octave lower: piccolo", -12 } };
    return all;
}

// The line of fifths: F is -1, C 0, G 1... B 5, F sharp 6, B flat -2
static int stepOnFifths(int i) { static const int step[7] = { 3, 0, 4, 1, 5, 2, 6 }; return step[((i + 1) % 7 + 7) % 7]; }
static int alterOnFifths(int i) { return int(std::floor((i + 1) / 7.0)); }
static constexpr int kNatural[7] = { 0, 2, 4, 5, 7, 9, 11 };

static int floorDiv(int a, int b) { return int(std::floor(double(a) / b)); }

int soundOf(int diatonic, int alter) {
    const int octave = floorDiv(diatonic, 7);
    return octave * 12 + kNatural[diatonic - octave * 7] + alter;
}

Spelling spell(int key, int fifths) {
    // Twelve names around the key: its own seven, then the raised and lowered ones that are usual in it
    for (int i = fifths - 3; i <= fifths + 8; ++i) {
        const int step = stepOnFifths(i), alter = alterOnFifths(i);
        if (((kNatural[step] + alter - key) % 12 + 12) % 12) continue;
        return { floorDiv(key - alter - kNatural[step], 12) * 7 + step, alter };
    }
    return { floorDiv(key, 12) * 7, 0 };
}

int alterOf(int diatonic, int fifths) {
    const int step = ((diatonic % 7) + 7) % 7;
    for (int i = fifths - 1; i <= fifths + 5; ++i) if (stepOnFifths(i) == step) return alterOnFifths(i);
    return 0;
}

int bottomLine(Clef c) {
    switch (c) {
    case Clef::Bass: return 25;             // G2
    case Clef::BassDown: return 18;
    case Clef::TrebleUp: return 44;
    case Clef::Percussion: return 0;
    default: return 37;                     // E4
    }
}

// ---------------------------------------------------------------------------
// Percussion
// ---------------------------------------------------------------------------
DrumPlace drumPlace(const QString& role, int fallback) {
    static const QHash<QString, DrumPlace> places = {
        { "kick", { 1, false } }, { "808", { 1, false } }, { "bass", { 1, false } }, { "snare", { 5, false } }, { "clap", { 5, true } }, { "rim", { 4, true } },
        { "hat", { 9, true } }, { "openhat", { 8, true } }, { "shaker", { 10, true } }, { "perc", { 6, false } }, { "tom", { 6, false } }, { "crash", { 11, true } },
        { "cymbal", { 11, true } }, { "ride", { 8, true } }, { "conga", { 3, false } }, { "cowbell", { 7, true } },
    };
    const auto it = places.find(role);
    return it != places.end() ? *it : DrumPlace { fallback, false };
}

QString drumRole(const Track& t, int key) {
    if (pads::is(t)) { const int pad = pads::padOf(key); return pad < 0 ? QString() : pads::role(pads::name(t, pad)); }
    return pads::role(t.name);
}

bool isPercussion(const Track& t) {
    if (pads::is(t)) return true;
    const QString role = pads::role(t.name);
    return t.type == InstrumentType::Sampler && !role.isEmpty() && role != QStringLiteral("bass");
}

// ---------------------------------------------------------------------------
// Rhythm
// ---------------------------------------------------------------------------
std::vector<Piece> split(int from, int to, bool rest, const std::vector<bool>& triplets, const TimeSignature& meter) {
    const int barTicks = meter.barTicks(), pulse = meter.pulseTicks();
    const bool four = meter == TimeSignature {}, sway = pulse == 3 * PPQ / 2;      // 6/8: beats of three eighths
    static constexpr Value kStraight[] = { { 1, 0 }, { 2, 1 }, { 2, 0 }, { 4, 1 }, { 4, 0 }, { 8, 1 }, { 8, 0 }, { 16, 1 }, { 16, 0 }, { 32, 0 } };
    static constexpr Value kTriplet[] = { { 4, 0, true }, { 8, 1, true }, { 8, 0, true }, { 16, 0, true } };
    const auto three = [&](int tick) { const size_t b = size_t(tick / PPQ); return b < triplets.size() && triplets[b]; };
    std::vector<Piece> out;
    for (int s = from; s < to;) {
        const int bar = s % barTicks, beat = bar % PPQ, sung = bar % pulse;
        int room = std::min(to - s, barTicks - bar);
        if (rest && !four && bar == 0 && room == barTicks) { out.push_back({ s, { 1, 0 }, barTicks }); s += barTicks; continue; }
        const Value* pick = nullptr;
        if (three(s) && !(beat == 0 && room >= PPQ)) {
            room = std::min(room, PPQ - beat);
            for (const Value& v : kTriplet) {
                if (v.ticks() > room || (rest && v.dots)) continue;
                if (v.ticks() == 48 && beat != 0 && beat != 48) continue;
                pick = &v;
                break;
            }
            if (!pick) pick = &kTriplet[3];
        } else {
            // A beat counted in three is entered only to go through it
            if (three(s + room - 1) && (s + room) % PPQ) if (const int before = room - (s + room) % PPQ; before > 0) room = before;
            for (const Value& v : kStraight) {
                const int t = v.ticks();
                if (t > room) continue;
                bool ok;
                if (sway) {
                    if (sung == 0) ok = t <= pulse || t % pulse == 0;
                    else if (sung % (PPQ / 2) == 0) ok = t <= pulse - sung;
                    else ok = t <= PPQ / 2 - sung % (PPQ / 2);
                    if (rest) ok &= t == pulse ? sung == 0 : !v.dots && sung % t == 0 && t <= PPQ;
                    if (ok) { pick = &v; break; }
                    continue;
                }
                if (!four && beat == 0) ok = bar == 0 || t <= PPQ || !rest;
                else if (!four && beat == PPQ / 2) ok = t <= PPQ / 2 || (!rest && t == PPQ);
                else if (beat == 0) ok = bar == 0 || (bar == 2 * PPQ && t <= 2 * PPQ) || t <= PPQ || (bar == PPQ && t <= 3 * PPQ && !rest);
                else if (beat == PPQ / 2) ok = t <= PPQ / 2 || (!rest && t == PPQ && bar % (2 * PPQ) == PPQ / 2);     // across the beat, never across the middle
                else if (beat % TICKS_PER_STEP == 0) ok = t <= PPQ - beat;
                else ok = t <= TICKS_PER_STEP - beat % TICKS_PER_STEP;
                if (rest) ok &= !v.dots && beat % std::min(t, PPQ) == 0 && (t < 2 * PPQ || (four && bar % t == 0));
                if (ok) { pick = &v; break; }
            }
            if (!pick) pick = &kStraight[9];
        }
        out.push_back({ s, *pick, rest && four && pick->base == 1 ? barTicks : 0 });
        s += pick->ticks();
    }
    return out;
}

namespace {

struct Sound { int start, end; Head head; };            // ticks of the score
struct Chord { int start, end; std::vector<Head> heads; };

// Which beats are counted in three: the notes there fall better on thirds than on quarters
std::vector<bool> findTriplets(const std::vector<Sound>& sounds, int bars, int smallest, const TimeSignature& meter) {
    const size_t beats = size_t(bars * meter.barTicks() / PPQ + 1);
    std::vector<double> straight(beats, 0), three = straight;
    std::vector<int> inside(beats, 0);
    if (meter.unit != 4) return std::vector<bool>(beats, false);      // already counted in three, or in eighths
    const auto away = [](int t, int grid) { const int m = t % grid; return double(std::min(m, grid - m)); };
    const auto look = [&](int tick, double weight) {
        const size_t b = size_t(tick / PPQ);
        const int t = tick % PPQ;
        if (tick < 0 || b >= straight.size() || t == 0) return;
        straight[b] += weight * away(t, std::min(smallest, TICKS_PER_STEP));
        three[b] += weight * std::min(away(t, 32), away(t, 16) + 1.5);
        ++inside[b];
    };
    for (const Sound& s : sounds) { look(s.start, 1); look(s.end, 0.4); }
    std::vector<bool> out(straight.size());
    for (size_t b = 0; b < out.size(); ++b) out[b] = inside[b] > 0 && straight[b] > 3 && three[b] < straight[b] * 0.5;
    return out;
}

int snap(int tick, int smallest, const std::vector<bool>& triplets) {
    const size_t b = size_t(std::max(0, tick) / PPQ);
    const int grid = b < triplets.size() && triplets[b] ? 16 : smallest;
    const int base = int(b) * PPQ;
    return base + int(std::lround(double(tick - base) / grid)) * grid;
}

// Two voices at most: a third line of notes is written with the first one
std::array<std::vector<Chord>, 2> findVoices(const std::vector<Sound>& sounds) {
    std::map<std::pair<int, int>, std::vector<Head>> groups;    // the longest first, at the same place
    for (const Sound& s : sounds) groups[{ s.start, -s.end }].push_back(s.head);
    std::array<std::vector<Chord>, 2> voices;
    for (auto& [at, heads] : groups) {
        Chord c { at.first, -at.second, heads };
        const auto end = [](const std::vector<Chord>& v) { return v.empty() ? 0 : v.back().end; };
        if (c.start >= end(voices[0])) { voices[0].push_back(c); continue; }
        // A note that hangs a little over the next one is a legato, not a voice
        Chord& before = voices[0].back();
        if (before.start < c.start && before.end - c.start <= TICKS_PER_STEP) { before.end = c.start; voices[0].push_back(c); continue; }
        if (c.start >= end(voices[1])) { voices[1].push_back(c); continue; }
        Chord* host = voices[1].back().start == c.start ? &voices[1].back() : before.start == c.start ? &before : nullptr;
        if (host) { host->heads.insert(host->heads.end(), heads.begin(), heads.end()); continue; }
        voices[1].back().end = c.start;
        voices[1].push_back(c);
    }
    for (auto& v : voices)
        for (Chord& c : v) {
            std::sort(c.heads.begin(), c.heads.end(), [](const Head& a, const Head& b) { return a.line < b.line || (a.line == b.line && a.key < b.key); });
            c.heads.erase(std::unique(c.heads.begin(), c.heads.end(), [](const Head& a, const Head& b) { return a.key == b.key; }), c.heads.end());
        }
    return voices;
}

void beam(Voice& v, int& next, int begin, const TimeSignature& meter) {
    // Under one beam: what is in the same beat; in the same half of the bar when all are plain eighths
    const auto wants = [](const Event& e) { return !e.rest() && e.value.base >= 8; };
    const auto group = [&](int unit, bool eighths) {
        for (size_t i = 0; i < v.events.size();) {
            size_t j = i;
            const int part = (v.events[i].tick - begin) / unit;
            while (j < v.events.size() && v.events[j].beam < 0 && wants(v.events[j]) && (v.events[j].tick - begin) / unit == part &&
                   (!eighths || v.events[j].value == Value { 8, 0, false })) ++j;
            const bool whole = !eighths || (j - i == 4 && (v.events[i].tick - begin) % unit == 0);
            if (j - i >= 2 && whole) { for (size_t k = i; k < j; ++k) v.events[k].beam = next; ++next; }
            i = std::max(j, i + 1);
        }
    };
    if (meter == TimeSignature {}) group(2 * PPQ, true);
    group(std::max(PPQ, meter.pulseTicks()), false);
}

// Music that gets louder, or softer, note after note. Hands that are never quite even, and accents, do not count
std::vector<Swell> findSwells(const std::vector<Sound>& sounds) {
    std::map<int, std::pair<double, int>> at;
    for (const Sound& s : sounds) { auto& [sum, n] = at[s.start]; sum += s.head.velocity; ++n; }
    std::vector<std::pair<int, double>> v;
    for (const auto& [tick, x] : at) v.push_back({ tick, x.first / x.second });
    std::vector<Swell> out;
    for (size_t i = 0; i + 3 < v.size();) {
        size_t next = i + 1;
        for (const double way : { 1.0, -1.0 }) {
            size_t j = i;
            double most = 0;
            while (j + 1 < v.size() && (v[j + 1].second - v[j].second) * way > 0.004) { most = std::max(most, (v[j + 1].second - v[j].second) * way); ++j; }
            const double all = (v[j].second - v[i].second) * way;
            if (j < i + 3 || all < 0.18 || most > all * 0.6 || v[j].first - v[i].first < PPQ) continue;
            out.push_back({ v[i].first, v[j].first, way > 0 });
            next = j;
        }
        i = next;
    }
    return out;
}

Staff write(std::vector<Sound> sounds, Clef clef, int bars, int fifths, int smallest, const TimeSignature& meter, int written = 0) {
    const int barTicks = meter.barTicks();
    Staff staff;
    staff.clef = clef;
    staff.bars.resize(size_t(bars));
    const auto triplets = findTriplets(sounds, bars, smallest, meter);
    for (Sound& s : sounds) {
        s.start = snap(s.start, smallest, triplets);
        s.end = std::max(s.start + (triplets[std::min(size_t(s.start / PPQ), triplets.size() - 1)] ? 16 : smallest), snap(s.end, smallest, triplets));
        s.end = std::min(s.end, bars * barTicks);
    }
    std::erase_if(sounds, [&](const Sound& s) { return s.start >= bars * barTicks; });
    const auto voices = findVoices(sounds);
    for (const auto& voice : voices)
        for (size_t i = 0; i < voice.size();) {
            const auto goesOn = [&](size_t k) { return std::any_of(voice[k].heads.begin(), voice[k].heads.end(), [](const Head& h) { return h.marks & Note::Slur; }) && k + 1 < voice.size() && voice[k + 1].start - voice[k].end <= PPQ / 2; };
            size_t j = i;
            while (goesOn(j)) ++j;
            if (j > i) staff.slurs.push_back({ voice[i].start, voice[j].start, voice[i].heads.front().source, voice[j].heads.front().source });
            i = std::max(j, i + 1);
        }
    int nextBeam = 0;
    for (size_t v = 0; v < 2; ++v) {
        int at = 0;
        const auto put = [&](int from, int to, const std::vector<Head>& heads) {
            const auto pieces = split(from, to, heads.empty(), triplets, meter);
            for (size_t i = 0; i < pieces.size(); ++i) {
                Event e;
                e.tick = pieces[i].tick;
                e.value = pieces[i].value;
                e.heads = heads;
                for (Head& h : e.heads) { h.tieIn = i > 0; h.tieOut = i + 1 < pieces.size(); }
                e.fullBar = pieces[i].fullBar;
                staff.bars[size_t(e.tick / barTicks)].voices[v].events.push_back(e);
            }
        };
        for (const Chord& c : voices[v]) {
            if (c.start > at) put(at, c.start, {});
            put(c.start, c.end, c.heads);
            at = c.end;
        }
        if (at < bars * barTicks) put(at, bars * barTicks, {});
    }
    staff.swells = findSwells(sounds);
    int dynamic = 0;
    for (size_t number = 0; number < staff.bars.size(); ++number) {
        Bar& b = staff.bars[number];
        const auto notes = [](const Voice& v) { int n = 0; double sum = 0; for (const Event& e : v.events) for (const Head& h : e.heads) { sum += h.line; ++n; } return n ? sum / n : -1e9; };
        const double first = notes(b.voices[0]), second = notes(b.voices[1]);
        // Alone in its bar, a voice is written as if there were no other
        if (second < -1e8) b.voices[1].events.clear();
        else if (first < -1e8) { std::swap(b.voices[0], b.voices[1]); b.voices[1].events.clear(); }
        else {
            b.voices[0].stems = first >= second ? 1 : -1;
            b.voices[1].stems = -b.voices[0].stems;
            // its rests would only be in the way of the other voice
            std::erase_if(b.voices[1].events, [](const Event& e) { return e.rest(); });
        }
        for (Voice& v : b.voices) beam(v, nextBeam, int(number) * barTicks, meter);

        // Accidentals last until the end of the bar, on their line
        if (clef != Clef::Percussion) {
            std::vector<Event*> order;
            for (Voice& v : b.voices) for (Event& e : v.events) order.push_back(&e);
            std::stable_sort(order.begin(), order.end(), [](const Event* x, const Event* y) { return x->tick < y->tick; });
            std::map<int, int> now;
            for (Event* e : order)
                for (Head& h : e->heads) {
                    const Spelling s = spell(h.key + written, fifths);
                    const auto it = now.find(s.diatonic);
                    const int before = it != now.end() ? it->second : alterOf(s.diatonic, fifths);
                    if (!h.tieIn && before != s.alter)
                        h.accidental = s.alter == 1 ? Accidental::Sharp : s.alter == -1 ? Accidental::Flat : s.alter == 2 ? Accidental::DoubleSharp : s.alter == -2 ? Accidental::DoubleFlat : Accidental::Natural;
                    if (!h.tieIn) now[s.diatonic] = s.alter;
                }
        }
        // How loud the bar is, when it is not as loud as before. A hairpin says it while it lasts
        const int barStart = int(number) * barTicks;
        if (std::any_of(staff.swells.begin(), staff.swells.end(), [&](const Swell& w) { return w.from < barStart && w.to > barStart; })) { dynamic = 0; continue; }
        const auto begins = std::find_if(staff.swells.begin(), staff.swells.end(), [&](const Swell& w) { return w.from >= barStart && w.from < barStart + barTicks; });
        const int until = begins != staff.swells.end() ? begins->from : barStart + barTicks;
        double loud = 0;
        int count = 0;
        for (const Voice& v : b.voices) for (const Event& e : v.events) for (const Head& h : e.heads) if (!h.tieIn && e.tick <= until) { loud += h.velocity; ++count; }
        if (count) {
            const double level = loud / count * 8;      // 0.8: mf to f
            const int mark = std::clamp(int(std::ceil(level - 0.42)), 1, 8);
            if (!dynamic || std::abs(level + 0.1 - dynamic) > 0.9) if (mark != dynamic) { b.dynamic = mark; dynamic = mark; }
        }
    }
    return staff;
}

} // namespace

// The chords of all the tracks, by their name in the key
static std::vector<Label> harmony(std::vector<Note> heard, const Score& score, int written, int fifths) {
    std::sort(heard.begin(), heard.end(), [](const Note& a, const Note& b) { return a.start < b.start; });
    const auto spans = noteedits::harmony(heard, score.bars, score.barTicks());
    std::vector<Label> out;
    for (const auto& c : spans) {
        QString name = c.name;      // written with sharps: in the words of the key instead
        const auto reword = [&](qsizetype at) {
            const int pitch = int(QStringLiteral("C.D.EF.G.A.B").indexOf(name[at]));
            const bool sharp = at + 1 < name.size() && name[at + 1] == QLatin1Char('#');
            if (pitch < 0) return;
            const Spelling n = spell(60 + pitch + (sharp ? 1 : 0) + written, fifths);
            name.replace(at, sharp ? 2 : 1, QString(QStringLiteral("CDEFGAB")[((n.diatonic % 7) + 7) % 7]) + QString(std::abs(n.alter), QChar(n.alter > 0 ? 0x266F : 0x266D)));
        };
        if (const qsizetype slash = name.lastIndexOf(QLatin1Char('/')); slash > 0) reword(slash + 1);
        reword(0);
        if (out.empty() || out.back().text != name) out.push_back({ c.start, name });
    }
    return out;
}

// The words of the song on the notes of a staff: each line on the notes that are played from its time to the
// one of the next, a syllable for each note
static std::vector<Word> sing(const Project& p, const Staff& staff, int start) {
    std::vector<int> notes;
    for (const Bar& b : staff.bars) for (const Voice& v : b.voices) for (const Event& e : v.events)
        if (std::any_of(e.heads.begin(), e.heads.end(), [](const Head& h) { return !h.tieIn; })) notes.push_back(e.tick);
    std::sort(notes.begin(), notes.end());
    notes.erase(std::unique(notes.begin(), notes.end()), notes.end());
    std::vector<int> times;
    for (const LyricLine& l : p.lyrics) if (l.tick >= 0) times.push_back(l.tick - start);
    std::sort(times.begin(), times.end());
    // A line is timed by hand: it begins on the nearest note, that may come a little before
    const auto first = [&](int tick) {
        auto n = std::lower_bound(notes.begin(), notes.end(), tick);
        if (n != notes.begin() && tick - *std::prev(n) < PPQ / 2 && (n == notes.end() || tick - *std::prev(n) < *n - tick)) --n;
        return n;
    };
    std::vector<Word> out;
    for (const LyricLine& l : p.lyrics) {
        if (!l.sung()) continue;
        const auto next = std::upper_bound(times.begin(), times.end(), l.tick - start);
        const auto a = first(l.tick - start), b = next == times.end() ? notes.end() : std::max(a, first(*next));
        std::vector<Syllable> pieces;
        if (const auto& cut = Extensions::get().syllables) pieces = cut(p, l.text);
        else for (const QString& w : l.text.split(QLatin1Char(' '), Qt::SkipEmptyParts)) pieces.push_back({ w, false });
        // More syllables than notes: the last note takes what is left. Fewer: the last syllable is held over the notes
        size_t k = 0;
        for (auto n = a; n != b && k < pieces.size(); ++n, ++k) {
            Word w { *n, pieces[k].text, pieces[k].goesOn, *n };
            if (n + 1 == b) for (; k + 1 < pieces.size(); ++k) { w.text += (w.goesOn ? QString() : QStringLiteral(" ")) + pieces[k + 1].text; w.goesOn = pieces[k + 1].goesOn; }
            else if (k + 1 == pieces.size()) w.until = *(b - 1);
            out.push_back(w);
        }
    }
    std::stable_sort(out.begin(), out.end(), [](const Word& x, const Word& y) { return x.tick < y.tick; });
    return out;
}

void breathe(std::vector<Note>& notes) {
    for (Note& n : notes) {
        if (!(n.marks & Note::Slur)) continue;
        const int end = n.start + n.length;
        const Note* next = nullptr;
        for (const Note& o : notes) if (!o.mute && o.start > n.start && o.start >= end - TICKS_PER_STEP / 2 && o.start <= end + PPQ / 2 && (!next || o.start < next->start)) next = &o;
        if (!next) continue;
        const bool again = std::any_of(notes.begin(), notes.end(), [&](const Note& o) { return o.start == next->start && o.key == n.key; });
        n.length = next->start - n.start + (again ? 0 : 3);
    }
}

Score read(const Project& p, const std::vector<int>& tracks, int start, int bars, const Options& options) {
    Score score;
    score.start = start;
    score.bars = std::max(1, bars);
    score.fifths = keySignature(p.scaleRoot, p.scale);
    score.bpm = p.bpm;
    score.meter = p.meter;
    const int end = start + score.bars * score.barTicks();
    std::vector<Note> heard;        // of all the melodic tracks: the harmony
    for (const int id : tracks) {
        const Track* t = p.track(id);
        if (!t || !t->isInstrument()) continue;
        std::vector<Sound> sounds;
        for (const Clip& c : p.clips) {
            if (c.type != ClipType::Notes || c.track != id || c.muted || c.start >= end || c.start + c.length <= start) continue;
            const Pattern* pat = p.pattern(c.patternId);
            if (!pat) continue;
            score.swing |= pat->swing > 0.05f;
            const int period = std::max(TICKS_PER_STEP, pat->length), stop = std::min(end, c.start + c.length);
            for (int rep = c.start - c.offset; rep < stop; rep += period)
                for (size_t i = 0; i < pat->notes.size(); ++i) {
                    const Note& n = pat->notes[i];
                    const int at = rep + n.start;
                    if (n.mute || n.start >= period || at < c.start || at < start || at >= stop) continue;
                    Sound s;
                    s.start = at - start;
                    s.end = std::min({ at + n.length, rep + period, stop }) - start;
                    s.head.key = std::clamp(n.key + c.transpose, 0, 127);
                    s.head.velocity = n.velocity;
                    s.head.roll = n.roll;
                    s.head.marks = n.marks;
                    s.head.slide = n.slide;
                    s.head.source = { c.id, int(i) };
                    s.head.track = id;
                    sounds.push_back(s);
                }
        }
        Part part;
        part.track = id;
        part.name = t->name;
        if (!isPercussion(*t)) part.written = t->written;
        part.fifths = part.written ? keySignature(((p.scaleRoot + part.written) % 12 + 12) % 12, p.scale) : score.fifths;
        if (isPercussion(*t)) {
            for (Sound& s : sounds) {
                const DrumPlace d = drumPlace(drumRole(*t, s.head.key), pads::is(*t) ? 2 + std::max(0, pads::padOf(s.head.key)) % 7 : 4);
                s.head.line = d.line;
                s.head.cross = d.cross;
            }
            // A drum has no length: it is written up to the next one, or to the end of its beat
            for (Sound& s : sounds) {
                const int bar = s.start / score.barTicks() * score.barTicks(), beat = p.meter.beatTicks();
                int next = bar + ((s.start - bar) / beat + 1) * beat;
                for (const Sound& o : sounds) if (o.start > s.start + 6) next = std::min(next, o.start);
                s.end = next;
            }
            part.staves.push_back(write(sounds, Clef::Percussion, score.bars, 0, options.smallest, p.meter));
            score.parts.push_back(std::move(part));
            continue;
        }
        if (options.chords) for (const Sound& s : sounds) { Note n; n.start = s.start; n.length = s.end - s.start; n.key = s.head.key; heard.push_back(n); }
        int low = 127, high = 0;
        double sum = 0;
        for (const Sound& s : sounds) { low = std::min(low, s.head.key); high = std::max(high, s.head.key); sum += s.head.key; }
        const double middle = sounds.empty() ? (t->type == InstrumentType::Bass808 ? 40 : 66) : sum / double(sounds.size()) + part.written;
        std::vector<Clef> clefs;
        switch (options.staves) {
        case StaffChoice::Treble: clefs = { Clef::Treble }; break;
        case StaffChoice::Bass: clefs = { Clef::Bass }; break;
        case StaffChoice::Grand: clefs = { Clef::Treble, Clef::Bass }; break;
        default:
            if (!sounds.empty() && !part.written && low < 53 && high > 67) clefs = { Clef::Treble, Clef::Bass };
            else clefs = { middle < 38 ? Clef::BassDown : middle < 58 ? Clef::Bass : middle > 88 ? Clef::TrebleUp : Clef::Treble };
        }
        for (size_t i = 0; i < clefs.size(); ++i) {
            std::vector<Sound> own;
            for (Sound s : sounds) {
                if (clefs.size() == 2 && (s.head.key >= 60) != (i == 0)) continue;
                s.head.line = spell(s.head.key + part.written, part.fifths).diatonic - bottomLine(clefs[i]);
                own.push_back(s);
            }
            part.staves.push_back(write(own, clefs[i], score.bars, part.fifths, options.smallest, p.meter, part.written));
        }
        if (part.staves.size() == 2) {
            // One dynamic for both hands, and one hairpin
            std::erase_if(part.staves[1].swells, [&](const Swell& w) { return std::any_of(part.staves[0].swells.begin(), part.staves[0].swells.end(), [&](const Swell& o) { return o.from < w.to && w.from < o.to; }); });
            int now = 0;
            for (size_t b = 0; b < size_t(score.bars); ++b) {
                int &up = part.staves[0].bars[b].dynamic, &down = part.staves[1].bars[b].dynamic;
                if (up == now) up = 0;
                if (up || down == now) down = 0;
                if (up || down) now = up ? up : down;
            }
        }
        if (options.words == id) { score.singer = int(score.parts.size()); score.words = sing(p, part.staves.front(), start); }
        score.parts.push_back(std::move(part));
    }
    if (options.sections)
        for (const Marker& m : p.markers) if (m.tick >= start && m.tick < end) score.sections.push_back({ m.tick - start, m.name });
    if (options.chords) score.chords = score.parts.size() == 1 ? harmony(heard, score, score.parts[0].written, score.parts[0].fifths) : harmony(heard, score, 0, score.fifths);
    return score;
}

} // namespace halfstar::score
