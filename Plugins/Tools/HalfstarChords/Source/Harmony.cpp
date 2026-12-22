// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#include "Harmony.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <map>

namespace halfstar::harmony {

static const char* const kSharps[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
static const char* const kFlats[12] = { "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" };
static int mod12(int n) { return (n % 12 + 12) % 12; }

static const std::map<QString, std::vector<int>>& types() {
    static const std::map<QString, std::vector<int>> all {
        { "", { 0, 4, 7 } }, { "m", { 0, 3, 7 } }, { "dim", { 0, 3, 6 } }, { "aug", { 0, 4, 8 } }, { "sus2", { 0, 2, 7 } }, { "sus4", { 0, 5, 7 } },
        { "7", { 0, 4, 7, 10 } }, { "maj7", { 0, 4, 7, 11 } }, { "m7", { 0, 3, 7, 10 } }, { "m(maj7)", { 0, 3, 7, 11 } }, { "m7b5", { 0, 3, 6, 10 } }, { "dim7", { 0, 3, 6, 9 } },
        { "7sus4", { 0, 5, 7, 10 } }, { "7#5", { 0, 4, 8, 10 } }, { "6", { 0, 4, 7, 9 } }, { "m6", { 0, 3, 7, 9 } }, { "add9", { 0, 4, 7, 14 } }, { "m(add9)", { 0, 3, 7, 14 } }, { "6/9", { 0, 4, 7, 9, 14 } },
        { "9", { 0, 4, 7, 10, 14 } }, { "maj9", { 0, 4, 7, 11, 14 } }, { "m9", { 0, 3, 7, 10, 14 } }, { "7b9", { 0, 4, 7, 10, 13 } }, { "7#9", { 0, 4, 7, 10, 15 } }, { "9sus4", { 0, 5, 7, 10, 14 } },
        { "m11", { 0, 3, 7, 10, 14, 17 } }, { "13", { 0, 4, 7, 10, 14, 21 } },
    };
    return all;
}

QString Chord::name(bool flats) const {
    const auto letter = [&](int n) { return QString::fromLatin1(flats ? kFlats[mod12(n)] : kSharps[mod12(n)]); };
    return letter(root) + type + (bass >= 0 && bass != root ? QLatin1Char('/') + letter(bass) : QString());
}

std::vector<int> Chord::steps() const {
    const auto it = types().find(type);
    return it == types().end() ? std::vector<int> { 0, 4, 7 } : it->second;
}

bool parse(const QString& name, Chord* out) {
    const auto letter = [&](qsizetype at, qsizetype* used) {
        const int pitch = at < name.size() ? int(QStringLiteral("C.D.EF.G.A.B").indexOf(name[at])) : -1;
        if (pitch < 0 || name[at] == QLatin1Char('.')) return -1;
        *used = 1;
        if (at + 1 < name.size() && name[at + 1] == QLatin1Char('#')) { *used = 2; return mod12(pitch + 1); }
        if (at + 1 < name.size() && name[at + 1] == QLatin1Char('b')) { *used = 2; return mod12(pitch - 1); }
        return pitch;
    };
    Chord c;
    qsizetype used = 0;
    if ((c.root = letter(0, &used)) < 0) return false;
    c.type = name.mid(used);
    if (const qsizetype slash = c.type.lastIndexOf(QLatin1Char('/')); slash >= 0) {
        qsizetype more = 0;
        const int bass = letter(used + slash + 1, &more);
        if (bass >= 0 && used + slash + 1 + more == name.size()) { c.bass = bass; c.type.truncate(slash); }
    }
    if (!types().count(c.type)) return false;
    *out = c;
    return true;
}

// ---------------------------------------------------------------------------
// In a key
// ---------------------------------------------------------------------------
QString kindName(Kind k) {
    switch (k) {
    case Kind::Triad: return QStringLiteral("Simple");
    case Kind::Seventh: return QStringLiteral("7th");
    case Kind::Ninth: return QStringLiteral("9th");
    case Kind::Sus2: return QStringLiteral("sus2");
    case Kind::Sus4: return QStringLiteral("sus4");
    default: return {};
    }
}

bool isMajor(ScaleType s) { return s == ScaleType::Major || s == ScaleType::None; }

bool writtenWithFlats(int root, ScaleType scale) {     // keys with flats: F, Bb, Eb, Ab, Db, and their relatives
    const int major = isMajor(scale) ? root : scale == ScaleType::Dorian ? root + 10 : scale == ScaleType::Phrygian ? root + 8 : root + 3;
    static const bool flats[12] = { false, true, false, true, false, true, false, false, true, false, true, false };
    return flats[mod12(major)];
}

static std::vector<int> notesOf(ScaleType s) {
    switch (s) {
    case ScaleType::HarmonicMinor: return { 0, 2, 3, 5, 7, 8, 11 };
    case ScaleType::Phrygian: return { 0, 1, 3, 5, 7, 8, 10 };
    case ScaleType::Dorian: return { 0, 2, 3, 5, 7, 9, 10 };
    case ScaleType::Minor: case ScaleType::MinorPentatonic: return { 0, 2, 3, 5, 7, 8, 10 };
    default: return { 0, 2, 4, 5, 7, 9, 11 };
    }
}

static QString typeOf(std::vector<int> steps) {
    std::sort(steps.begin(), steps.end());
    for (const auto& [name, s] : types()) if (s == steps) return name;
    return QStringLiteral("?");
}

static bool isMinorish(const QString& type) { return (type.startsWith(QLatin1Char('m')) && !type.startsWith(QLatin1String("maj"))) || type.startsWith(QLatin1String("dim")); }

// "bVII", "ii", "vii°": from the major scale, as musicians count
static QString roman(int semitones, const QString& type) {
    static const char* const names[12] = { "I", "bII", "II", "bIII", "III", "IV", "#IV", "V", "bVI", "VI", "bVII", "VII" };
    QString n = QString::fromLatin1(names[mod12(semitones)]);
    if (isMinorish(type)) for (QChar& c : n) if (c == QLatin1Char('I') || c == QLatin1Char('V')) c = c.toLower();
    if (type.startsWith(QLatin1String("dim")) || type == QLatin1String("m7b5")) n += QChar(u'°');
    return n;
}

QString degreeOf(const Chord& c, int root, ScaleType) { return roman(c.root - root, c.type); }

// How well a chord follows another in songs of today, by degrees above the tonic
static int follows(int from, int to, bool major) {
    struct Way { int from, to, weight; };
    static const Way inMajor[] = {
        { 0, 5, 3 }, { 0, 7, 3 }, { 0, 9, 3 }, { 0, 2, 2 }, { 0, 4, 2 }, { 0, 10, 1 }, { 2, 7, 3 }, { 2, 5, 1 }, { 2, 0, 1 }, { 2, 9, 1 }, { 4, 9, 3 }, { 4, 5, 3 }, { 4, 2, 1 },
        { 5, 0, 3 }, { 5, 7, 3 }, { 5, 9, 2 }, { 5, 2, 2 }, { 5, 4, 1 }, { 7, 0, 3 }, { 7, 9, 3 }, { 7, 5, 2 }, { 7, 4, 1 }, { 9, 5, 3 }, { 9, 7, 2 }, { 9, 2, 3 }, { 9, 0, 1 }, { 9, 4, 1 },
        { 11, 0, 3 }, { 11, 9, 1 }, { 10, 5, 3 }, { 10, 0, 2 }, { 8, 10, 3 }, { 8, 7, 2 }, { 8, 5, 1 }, { 3, 5, 2 }, { 3, 8, 2 },
    };
    static const Way inMinor[] = {
        { 0, 8, 3 }, { 0, 10, 3 }, { 0, 5, 3 }, { 0, 3, 2 }, { 0, 7, 2 }, { 0, 1, 1 }, { 1, 0, 3 }, { 1, 7, 2 }, { 2, 7, 3 }, { 2, 0, 1 }, { 3, 10, 3 }, { 3, 8, 2 }, { 3, 5, 2 }, { 3, 0, 1 },
        { 5, 0, 3 }, { 5, 7, 3 }, { 5, 8, 2 }, { 5, 10, 2 }, { 7, 0, 3 }, { 7, 8, 3 }, { 7, 5, 1 }, { 8, 10, 3 }, { 8, 3, 3 }, { 8, 0, 2 }, { 8, 7, 2 }, { 8, 5, 2 },
        { 10, 0, 3 }, { 10, 3, 3 }, { 10, 8, 3 }, { 10, 5, 1 }, { 11, 0, 3 }, { 9, 10, 1 }, { 9, 2, 1 },
    };
    const auto weigh = [&](const auto& list) { for (const Way& w : list) if (w.from == from && w.to == to) return w.weight; return 0; };
    return major ? weigh(inMajor) : weigh(inMinor);
}

std::vector<Option> options(int root, ScaleType scale, Kind kind, const Chord* before) {
    std::vector<Option> out;
    const std::vector<int> scaleNotes = notesOf(scale);
    const auto above = [&](int degree, int by) {        // so many notes of the scale higher, in semitones
        const int at = degree + by;
        return scaleNotes[size_t(at % 7)] + at / 7 * 12 - scaleNotes[size_t(degree)];
    };
    const bool major = isMajor(scale);
    const auto add = [&](int semitones, const QString& type, bool inKey) {
        Option o;
        o.chord.root = mod12(root + semitones);
        o.chord.type = type;
        o.degree = roman(semitones, type);
        o.inKey = inKey;
        if (before) {
            o.follows = follows(mod12(before->root - root), mod12(semitones), major);
            // A dominant wants to go down a fifth, wherever it comes from
            if ((before->type == QLatin1String("7") || before->type == QLatin1String("9")) && mod12(before->root - o.chord.root) == 7) o.follows = 3;
            if (before->root == o.chord.root) o.follows = 0;
        }
        out.push_back(o);
    };
    for (int d = 0; d < 7; ++d) {
        const std::vector<int> triad { 0, above(d, 2), above(d, 4) };
        std::vector<int> seventh = triad, ninth;
        seventh.push_back(above(d, 6));
        ninth = seventh;
        ninth.push_back(above(d, 8));
        QString type = QStringLiteral("?");
        if (kind == Kind::Sus2) type = typeOf({ 0, above(d, 1), above(d, 4) });
        if (kind == Kind::Sus4) type = typeOf({ 0, above(d, 3), above(d, 4) });
        if (kind == Kind::Ninth) type = typeOf(ninth);
        if (kind == Kind::Ninth && type == QLatin1String("?")) type = typeOf(seventh);
        if (kind == Kind::Seventh) type = typeOf(seventh);
        if (type == QLatin1String("?")) type = typeOf(triad);       // the scale has no such chord there
        add(scaleNotes[size_t(d)], type, true);
    }
    // Colours: borrowed from the other mode, and the dominants of the chords of the key
    const bool rich = kind == Kind::Seventh || kind == Kind::Ninth;
    struct Colour { int semitones; const char* simple; const char* seventh; };
    static const Colour forMajor[] = { { 5, "m", "m7" }, { 10, "", "7" }, { 8, "", "maj7" }, { 3, "", "maj7" }, { 2, "7", "9" }, { 4, "7", "7" }, { 9, "7", "7" }, { 0, "7", "7" } };
    static const Colour forMinor[] = { { 7, "7", "7b9" }, { 5, "", "7" }, { 1, "", "maj7" }, { 0, "", "maj7" }, { 0, "7", "7" }, { 3, "aug", "aug" }, { 2, "7", "7" }, { 9, "dim", "m7b5" } };
    const auto colours = [&](const auto& list) {
        for (const Colour& c : list) {
            const QString type = QString::fromLatin1(rich ? c.seventh : c.simple);
            const int pitch = mod12(root + c.semitones);
            if (std::none_of(out.begin(), out.end(), [&](const Option& o) { return o.chord.root == pitch && o.chord.type == type; })) add(c.semitones, type, false);
        }
    };
    if (major) colours(forMajor); else colours(forMinor);
    return out;
}

const std::vector<Progression>& progressions() {
    static const std::vector<Progression> all = [] {
        const auto make = [](const char* mood, bool major, std::initializer_list<std::pair<int, const char*>> chords) {
            Progression p { QString::fromLatin1(mood), major, {} };
            for (const auto& [root, type] : chords) p.chords.push_back({ root, QString::fromLatin1(type), -1 });
            return p;
        };
        return std::vector<Progression> {
            make("Uplifting", true, { { 0, "" }, { 7, "" }, { 9, "m" }, { 5, "" } }),
            make("Anthem", true, { { 9, "m" }, { 5, "" }, { 0, "" }, { 7, "" } }),
            make("Nostalgic", true, { { 0, "" }, { 9, "m" }, { 5, "" }, { 7, "" } }),
            make("Longing", true, { { 5, "maj7" }, { 7, "" }, { 4, "m7" }, { 9, "m7" } }),
            make("Tender", true, { { 0, "" }, { 4, "m" }, { 5, "" }, { 5, "m" } }),
            make("Soulful", true, { { 2, "m9" }, { 7, "13" }, { 0, "maj9" }, { 9, "m9" } }),
            make("Sunny", true, { { 0, "add9" }, { 5, "add9" }, { 0, "add9" }, { 7, "sus4" } }),
            make("Dark", false, { { 0, "m" }, { 8, "" }, { 3, "" }, { 10, "" } }),
            make("Epic", false, { { 0, "m" }, { 10, "" }, { 8, "" }, { 7, "" } }),
            make("Melancholic", false, { { 0, "m" }, { 5, "m" }, { 8, "" }, { 7, "m" } }),
            make("Hopeful", false, { { 8, "" }, { 10, "" }, { 0, "m" }, { 0, "m" } }),
            make("Menacing", false, { { 0, "m" }, { 1, "" }, { 0, "m" }, { 10, "" } }),
            make("Late night", false, { { 0, "m9" }, { 5, "m9" }, { 8, "maj7" }, { 7, "7#9" } }),
            make("Cinematic", false, { { 0, "m" }, { 3, "" }, { 10, "sus4" }, { 5, "" } }),
        };
    }();
    return all;
}

// ---------------------------------------------------------------------------
// Playing
// ---------------------------------------------------------------------------
QString voicingName(Voicing v) {
    switch (v) {
    case Voicing::Smooth: return QStringLiteral("Smooth");
    case Voicing::Root: return QStringLiteral("Root position");
    case Voicing::Open: return QStringLiteral("Open");
    case Voicing::Wide: return QStringLiteral("Wide");
    default: return {};
    }
}

int bassKey(const Chord& c) {
    const int n = c.bass >= 0 ? c.bass : c.root;
    return n < 4 ? 48 + n - 12 : 36 + n;        // from E, an octave and a half below middle C, to Eb
}

std::vector<int> voice(const Chord& c, Voicing v, const std::vector<int>& before, int centre) {
    std::vector<int> steps = c.steps();
    const auto middle = [](const std::vector<int>& keys) { double s = 0; for (const int k : keys) s += k; return s / double(keys.size()); };
    // The root nearest to the centre, a little below
    int base = centre - 4;
    base += mod12(c.root - base);
    if (base - (centre - 4) > 6) base -= 12;
    std::vector<int> keys;
    for (const int s : steps) keys.push_back(base + s);
    if (v == Voicing::Root) return keys;
    if (v == Voicing::Open) {                       // the second note from the bottom goes up
        std::sort(keys.begin(), keys.end());
        keys[1] += 12;
        for (int& k : keys) if (middle(keys) > centre + 8) k -= 12;
        std::sort(keys.begin(), keys.end());
        return keys;
    }
    if (v == Voicing::Wide) {                       // root and fifth below, the rest above
        std::vector<int> wide { base - 12, base - 12 + steps[2] };
        for (size_t i = 1; i < steps.size(); ++i) if (i != 2) wide.push_back(base + steps[i]);
        wide.push_back(base + 12);
        std::sort(wide.begin(), wide.end());
        wide.erase(std::unique(wide.begin(), wide.end()), wide.end());
        return wide;
    }
    // Smooth: every inversion around the centre; the one whose notes move the least
    std::vector<int> pitches;
    for (const int s : steps) pitches.push_back(mod12(c.root + s));
    std::sort(pitches.begin(), pitches.end());
    pitches.erase(std::unique(pitches.begin(), pitches.end()), pitches.end());
    std::vector<int> best;
    double least = 1e9;
    for (int low = centre - 14; low <= centre + 4; ++low) {
        if (std::find(pitches.begin(), pitches.end(), mod12(low)) == pitches.end()) continue;
        std::vector<int> tried;
        for (int k = low; tried.size() < pitches.size(); ++k) if (std::find(pitches.begin(), pitches.end(), mod12(k)) != pitches.end()) tried.push_back(k);
        double cost = std::abs(middle(tried) - centre) * (before.empty() ? 1.0 : 0.35);
        if (before.empty() && mod12(low) != c.root) cost += 1.5;        // the first chord sits on its root when it can
        for (const int k : tried) { int near = 99; for (const int b : before) near = std::min(near, std::abs(b - k)); if (!before.empty()) cost += near; }
        // Two notes a semitone apart at the bottom are muddy
        if (tried.size() > 1 && tried[1] - tried[0] == 1) cost += 2;
        if (cost < least) { least = cost; best = tried; }
    }
    return best;
}

namespace {
// Sixteen steps to a bar: x a chord, - it is held, . silence. Broken chords: how their notes come
enum class Broken { No, Up, UpDown };
struct Rhythm { const char* name; const char* steps; Broken broken = Broken::No; int rate = 0; };
const Rhythm kRhythms[] = {
    { "Held", "x---------------" }, { "Halves", "x-------x-------" }, { "Quarters", "x---x---x---x---" }, { "Ballad", "x-----x-x---x---" }, { "Push", "x-----x---x-x---" },
    { "Off-beat", "..x-..x-..x-..x-" }, { "Stabs", "x-.x-.x-..x-.x-." }, { "Dembow", "x--x--x-x--x--x-" }, { "Pulse", "x-x-x-x-x-x-x-x-" },
    { "Arpeggio", "", Broken::Up, 48 }, { "Fast arpeggio", "", Broken::Up, 24 }, { "Rolling", "", Broken::UpDown, 24 },
};
} // namespace

int rhythmCount() { return int(std::size(kRhythms)); }
QString rhythmName(int r) { return r >= 0 && r < rhythmCount() ? QString::fromLatin1(kRhythms[r].name) : QString(); }

std::vector<Note> play(const std::vector<int>& keys, int bass, int rhythm, int start, int end, int barTicks) {
    std::vector<Note> out;
    if (keys.empty() || end <= start) return out;
    const Rhythm& r = kRhythms[std::clamp(rhythm, 0, rhythmCount() - 1)];
    const auto put = [&](int from, int to, int key, float velocity) {
        Note n;
        n.start = from;
        n.length = std::max(1, to - from);
        n.key = std::clamp(key, 0, 127);
        n.velocity = velocity;
        out.push_back(n);
    };
    if (bass >= 0) put(start, end, bass, 0.75f);
    if (r.broken != Broken::No) {
        std::vector<int> order = keys;
        std::sort(order.begin(), order.end());
        if (order.size() < 4) order.push_back(order[0] + 12);
        if (r.broken == Broken::UpDown) for (size_t i = order.size() - 1; i-- > 1;) order.push_back(order[i]);
        size_t i = 0;
        for (int at = start; at < end; at += r.rate, ++i) put(at, std::min(end, at + r.rate), order[i % order.size()], (at - start) % PPQ == 0 ? 0.78f : 0.64f);
        return out;
    }
    const auto sign = [&](int tick) { return r.steps[tick % barTicks / TICKS_PER_STEP % 16]; };
    for (int at = start; at < end;) {
        // A chord that would have begun before is struck where this one comes
        const char s = sign(at);
        if (s == '.' || (s == '-' && at != start)) { at += TICKS_PER_STEP; continue; }
        int to = at + TICKS_PER_STEP;
        while (to < end && sign(to) == '-' && to % barTicks) to += TICKS_PER_STEP;
        for (const int k : keys) put(at, std::min(to, end), k, at % barTicks == 0 || at == start ? 0.76f : 0.68f);
        at = to;
    }
    return out;
}

} // namespace halfstar::harmony
