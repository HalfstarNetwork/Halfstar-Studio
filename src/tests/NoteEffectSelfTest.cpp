// Note effects: which notes reach the instrument, when, and that all of them are let go.
#include "NoteEffectSelfTest.h"
#include "audio/Sample.h"
#include "core/App.h"
#include "core/Extensions.h"
#include "core/Freeze.h"
#include "core/Layers.h"
#include "core/NoteEffects.h"
#include "core/Presets.h"
#include "ui/TrackActions.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <random>
#include <set>

namespace halfstar {

namespace {

int failures = 0;
void check(bool ok, const char* what) {
    fprintf(stderr, "%s %s\n", ok ? "PASS" : "FAIL", what);
    failures += !ok;
}

constexpr double RATE = 48000;

struct Heard { int start, length, key; float velocity; };
struct Played { double on, off; int key; float velocity = 0.8f; bool live = false; };     // ticks

NoteSlot slot(int uid, const QString& type, const std::map<QString, float>& values = {}) {
    NoteSlot s { uid, type, false, defaultValues(notefx::paramsOf(type)) };
    const auto& infos = notefx::paramsOf(type);
    for (const auto& [name, v] : values) {
        const auto it = std::find_if(infos.begin(), infos.end(), [&, n = name](const ParamInfo& p) { return p.name == n; });
        if (it == infos.end()) { fprintf(stderr, "no setting called %s\n", qPrintable(name)); ++failures; continue; }
        s.params[size_t(it - infos.begin())] = v;
    }
    return s;
}

// The song from tick 0, at 120 BPM, cut into blocks of any length
struct Run {
    std::vector<Heard> notes;
    int left = 0;               // notes that nobody let go
    int doubled = 0;            // a key that goes down when it already is
};
Run run(const std::vector<NoteSlot>& effects, std::vector<Played> played, double length, int block = 128, bool playing = true, ScaleType scale = ScaleType::None, int root = 0, double bpm = 120) {
    const double tps = bpm * PPQ / 60 / RATE;
    NoteChain chain;
    chain.sync(effects);
    chain.takeChanged(effects);
    NoteClock clock;
    clock.playing = playing;
    clock.scale = scale;
    clock.scaleRoot = root;
    clock.ticksPerSecond = bpm * PPQ / 60;
    Run out;
    struct Open { double at; int key; float velocity; };
    std::map<int, Open> open;
    std::set<int> keys;
    std::mt19937 random(7);
    double t = 0;
    while (t < length) {
        const int n = block > 0 ? block : 1 + int(random() % 128);
        const double from = t - NoteClock::EARLY * tps, to = t + n * tps - NoteClock::EARLY * tps;
        std::vector<NoteEvent> events;
        const auto offset = [&](double tick) { return std::clamp(int(std::floor((tick - t) / tps + NoteClock::EARLY)), 0, n - 1); };
        for (size_t i = 0; i < played.size(); ++i) {
            const Played& p = played[i];
            if (p.on >= from && p.on < to) events.push_back({ offset(p.on), true, p.key, p.velocity, false, int(i) + 1, p.live });
            if (p.off >= from && p.off < to) events.push_back({ offset(p.off), false, p.key, 0, false, int(i) + 1, p.live });
        }
        NoteChain::sort(events);
        const NoteChain::Part part { 0, n, t, tps, 0 };
        chain.process(events, effects, &part, 1, clock);
        for (const NoteEvent& e : events) {
            const double at = t + e.offset * tps;
            if (e.on) {
                out.doubled += !keys.insert(e.key).second;
                open[e.voiceTag] = { at, e.key, e.velocity };
            } else if (const auto it = open.find(e.voiceTag); it != open.end()) {
                keys.erase(it->second.key);
                out.notes.push_back({ int(std::lround(it->second.at)), int(std::lround(at - it->second.at)), it->second.key, it->second.velocity });
                open.erase(it);
            }
        }
        t += n * tps;
    }
    out.left = int(open.size());
    std::stable_sort(out.notes.begin(), out.notes.end(), [](const Heard& a, const Heard& b) { return a.start < b.start || (a.start == b.start && a.key < b.key); });
    return out;
}
std::vector<int> keysOf(const Run& r) { std::vector<int> k; for (const auto& n : r.notes) k.push_back(n.key); return k; }
std::vector<int> startsOf(const Run& r) { std::vector<int> k; for (const auto& n : r.notes) k.push_back(n.start); return k; }
using V = std::vector<int>;
bool same(const Run& a, const Run& b) {
    return a.notes.size() == b.notes.size() && a.left == b.left && std::equal(a.notes.begin(), a.notes.end(), b.notes.begin(), [](const Heard& x, const Heard& y) { return x.start == y.start && std::abs(x.length - y.length) <= 1 && x.key == y.key && std::abs(x.velocity - y.velocity) < 1e-5f; });
}

} // namespace

int runNoteEffectSelfTest() {
    failures = 0;
    const std::vector<Played> chord { { 0, 96, 60 }, { 0, 96, 64 }, { 0, 96, 67 } };
    const auto arp = [](std::map<QString, float> v = {}) { return slot(1, QStringLiteral("arpeggiator"), v); };
    const float length50 = 0.5f;

    // ---- Guitarist ----
    {
        const auto plays = [](std::map<QString, float> v = {}) { v.insert({ QStringLiteral("Loose"), 0.f }); return slot(1, QStringLiteral("guitarist"), v); };
        // Known by all who have held a guitar
        const auto first = [&](const std::vector<int>& held, float fret = 0) {
            std::vector<Played> chord;
            for (const int k : held) chord.push_back({ 0, 90, k });
            const Run r = run({ plays({ { "Sweep", 0 }, { "Fret", fret } }) }, chord, 200);
            V keys;
            for (const auto& n : r.notes) if (n.start == 0) keys.push_back(n.key);
            return keys;
        };
        const V e = first({ 52, 56, 59 }), a = first({ 57, 60, 64 }), c = first({ 60, 64, 67 }), g = first({ 55, 59, 62 }), high = first({ 60, 64, 67 }, 8);
        const auto print = [](const char* name, const V& keys) { fprintf(stderr, "     %s:", name); for (const int k : keys) fprintf(stderr, " %d", k); fprintf(stderr, "\n"); };
        print("E", e); print("A minor", a); print("C", c); print("G", g); print("C at the eighth fret", high);
        check(e == V { 40, 47, 52, 56, 59, 64 } && a == V { 45, 52, 57, 60, 64 } && c == V { 48, 52, 55, 60, 64 } && high == V { 48, 55, 60, 64, 67, 72 }, "guitarist: E, A minor, C and a barred C, where every guitarist puts them");
        const std::vector<Played> long1 { { 0, 384, 60 }, { 0, 384, 64 }, { 0, 384, 67 } };
        const Run fire = run({ plays({ { "Sweep", 0 } }) }, long1, 500);
        std::set<int> strokes;
        for (const auto& n : fire.notes) strokes.insert(n.start);
        check(strokes == std::set<int> { 0, 96, 144, 240, 288, 336 } && fire.left == 0 && fire.doubled == 0, "guitarist: down, down-up, up-down-up");
        const Run swept = run({ plays({ { "Sweep", 20 } }) }, long1, 500);
        const auto order = [&](int from) { V keys; for (const auto& n : swept.notes) if (n.start >= from && n.start < from + 40) keys.push_back(n.key); return keys; };
        const V down = order(0), up = order(240);
        check(std::is_sorted(down.begin(), down.end()) && down.size() == 5 && std::is_sorted(up.rbegin(), up.rend()) && up.size() == 5, "guitarist: from the low string when the hand goes down, from the high one when it goes up");
        // Two chords, the second one between two strokes; what is held by nobody stops
        const Run moved = run({ plays({ { "Style", 2 }, { "Sweep", 0 } }) }, { { 0, 48, 60 }, { 0, 48, 64 }, { 0, 48, 67 }, { 48, 100, 57 }, { 48, 100, 60 }, { 48, 100, 64 } }, 500);
        bool second = false, over = true;
        for (const auto& n : moved.notes) { second |= n.start == 48 && n.key == 45; over &= n.start + n.length <= 101; }
        check(second && over && moved.left == 0, "guitarist: a new chord is heard at once, and none rings when the keys are up");
        // Every style, cut in blocks of any length: the same notes, and none that stays
        bool clean = true, alike = true;
        const int styles = notefx::paramsOf(QStringLiteral("guitarist"))[0].choices.size();
        for (int s = 0; s < styles; ++s)
            for (const float kind : { 0.f, 1.f, 2.f }) {
                const auto one = slot(1, QStringLiteral("guitarist"), { { "Style", float(s) }, { "Chords", kind }, { "Loose", 0.5f }, { "Swing", 0.3f } });
                const Run x = run({ one }, long1, 700), y = run({ one }, long1, 700, 0);
                clean &= x.left == 0 && x.doubled == 0 && x.notes.size() > 3;
                alike &= same(x, y);
                if (x.left || x.doubled || x.notes.size() <= 3 || !same(x, y)) fprintf(stderr, "     style %d, chords %.0f: %zu notes, %d left, %d doubled, %s\n", s, double(kind), x.notes.size(), x.left, x.doubled, same(x, y) ? "same" : "not the same");
            }
        check(styles > 15 && clean, "guitarist: every style lets go of its strings");
        check(alike, "guitarist: the same notes, however the song is cut");
    }

    // ---- Arpeggiator ----
    {
        const Run up = run({ arp({ { "Length", length50 } }) }, chord, 200);
        check(keysOf(up) == V { 60, 64, 67, 60 } && startsOf(up) == V { 0, 24, 48, 72 } && up.left == 0 && up.notes[0].length == 12, "arpeggiator: up, one note per sixteenth, for as long as the keys are held");
        check(keysOf(run({ arp({ { "Order", 1 } }) }, chord, 200)) == V { 67, 64, 60, 67 }, "arpeggiator: down");
        check(keysOf(run({ arp({ { "Order", 2 }, { "Rate", 11 } }) }, chord, 200)) == V { 60, 64, 67, 64, 60, 64, 67, 64 }, "arpeggiator: up and down, the ends once");
        check(keysOf(run({ arp({ { "Order", 5 }, { "Octaves", 2 }, { "Rate", 11 } }) }, chord, 200)) == V { 60, 79, 64, 76, 67, 72, 60, 79 }, "arpeggiator: outside in, two octaves");
        check(keysOf(run({ arp({ { "Order", 4 } }) }, { { 0, 96, 67 }, { 0, 96, 60 } }, 200)) == V { 67, 60, 67, 60 }, "arpeggiator: as played");
        check(run({ arp({ { "Order", 7 } }) }, chord, 200).notes.size() == 12, "arpeggiator: whole chords in rhythm");
        check(keysOf(run({ arp({ { "Repeat", 2 } }) }, chord, 200)) == V { 60, 60, 64, 64 }, "arpeggiator: each note twice");
        check(startsOf(run({ arp({ { "Swing", 1 } }) }, chord, 200)) == V { 0, 36, 48, 84 }, "arpeggiator: swing");
        check(startsOf(run({ arp({ { "Hits", 3 }, { "Of steps", 8 } }) }, { { 0, 384, 60 } }, 400)) == V { 0, 72, 144, 192, 264, 336 }, "arpeggiator: three hits spread over eight steps");
        const Run accents = run({ arp({ { "Accent", 1 }, { "Accent every", 2 } }) }, { { 0, 96, 60 } }, 200);
        check(accents.notes.size() == 4 && accents.notes[0].velocity > accents.notes[1].velocity * 2 && accents.notes[2].velocity == accents.notes[0].velocity, "arpeggiator: accents");
        const Run random = run({ arp({ { "Order", 6 }, { "Rate", 11 }, { "Octaves", 2 } }) }, { { 0, 384, 60 }, { 0, 384, 64 }, { 0, 384, 67 } }, 500);
        bool twice = false;
        for (size_t i = 1; i < random.notes.size(); ++i) twice |= random.notes[i].key == random.notes[i - 1].key;
        check(random.notes.size() == 32 && !twice && [&] { const V k = keysOf(random); return std::set<int>(k.begin(), k.end()).size() == 6; }(), "arpeggiator: random, all the notes, none twice in a row");
        // Chords that follow each other
        const std::vector<Played> two { { 0, 48, 60 }, { 0, 48, 64 }, { 48, 96, 62 }, { 48, 96, 65 } };
        const Run change = run({ arp() }, two, 200);
        check(keysOf(change) == V { 60, 64, 62, 65 } && startsOf(change) == V { 0, 24, 48, 72 }, "arpeggiator: begins again with the next chord");
        // A dotted rate begins on the chord, wherever it is
        check(startsOf(run({ arp({ { "Rate", 5 } }) }, { { 400, 592, 60 } }, 700)) == V { 400, 472, 544 }, "arpeggiator: steps counted from the chord");
        check(startsOf(run({ arp({ { "Rate", 5 }, { "Steps count from", 1 } }) }, { { 400, 592, 60 } }, 700)) == V { 432, 504, 576 }, "arpeggiator: or from the song");
        // By hand, a little early and a little late
        check(startsOf(run({ arp() }, { { 93, 150, 60, 0.8f, true } }, 300)) == V { 96, 120, 144 }, "arpeggiator: a key pressed too early waits for the grid");
        check(startsOf(run({ arp() }, { { 100, 150, 60, 0.8f, true } }, 300)) == V { 100, 120, 144 }, "arpeggiator: a key pressed too late joins the grid");
        check(startsOf(run({ arp() }, { { 100, 150, 60, 0.8f, true } }, 300, 128, false)) == V { 100, 124, 148 }, "arpeggiator: at once when the song is stopped");
        const Run held = run({ arp({ { "Hold", 1 } }) }, { { 0, 10, 60 }, { 96, 100, 72 } }, 190);
        check(keysOf(held) == V { 60, 60, 60, 60, 72, 72, 72, 72 } && held.left == 0, "arpeggiator: holds the last chord");
    }

    // ---- The others ----
    {
        const auto chords = [](std::map<QString, float> v = {}) { return slot(2, QStringLiteral("chord"), v); };
        const std::vector<Played> d { { 0, 48, 62 } };
        check(keysOf(run({ chords() }, d, 100, 128, true, ScaleType::Major)) == V { 62, 65, 69 }, "chord: D is minor in C major");
        check(keysOf(run({ chords({ { "Chord", 1 } }) }, { { 0, 48, 67 } }, 100, 128, true, ScaleType::Major)) == V { 67, 71, 74, 77 }, "chord: the seventh of G in C major");
        check(keysOf(run({ chords({ { "Chord", 5 }, { "Inversion", 1 }, { "Bass note", 1 } }) }, d, 100)) == V { 50, 66, 69, 74 }, "chord: major, inverted, with its bass");
        const Run shared = run({ chords({ { "Chord", 5 } }) }, { { 0, 48, 60 }, { 24, 96, 64 } }, 200);      // E is in both
        check(shared.left == 0 && shared.doubled == 0, "chord: a key shared by two chords is let go once");

        const auto scales = [](std::map<QString, float> v = {}) { return slot(3, QStringLiteral("scale"), v); };
        const std::vector<Played> chromatic { { 0, 10, 60 }, { 20, 30, 61 }, { 40, 50, 63 }, { 60, 70, 66 } };
        check(keysOf(run({ scales() }, chromatic, 100, 128, true, ScaleType::Major)) == V { 60, 60, 62, 65 }, "scale: nearest note of the key of the song");
        check(keysOf(run({ scales({ { "Other notes", 2 } }) }, chromatic, 100, 128, true, ScaleType::Major)) == V { 60, 62, 64, 67 }, "scale: the note above");
        check(run({ scales({ { "Other notes", 3 } }) }, chromatic, 100, 128, true, ScaleType::Major).notes.size() == 1, "scale: other notes are silent");
        check(keysOf(run({ scales({ { "Key", 3 }, { "Scale", 2 }, { "Steps", 2 } }) }, { { 0, 10, 62 } }, 100)) == V { 66 }, "scale: a third higher in D major");

        const Run strummed = run({ slot(4, QStringLiteral("strum"), { { "Between strings", 20 } }) }, chord, 200);
        check(keysOf(strummed) == V { 60, 64, 67 } && startsOf(strummed) == V { 0, 4, 8 } && strummed.notes[2].length == 96 && strummed.notes[2].velocity < strummed.notes[0].velocity, "strum: one string after the other, each as long");
        const Run echoed = run({ slot(5, QStringLiteral("echo"), { { "Time", 6 }, { "Repeats", 2 }, { "Fade", 0.5f }, { "Climb", 12 } }) }, { { 0, 24, 60 } }, 300);
        check(keysOf(echoed) == V { 60, 72, 84 } && startsOf(echoed) == V { 0, 48, 96 } && std::abs(echoed.notes[2].velocity - 0.2f) < 1e-4f && echoed.notes[1].length == 24 && echoed.left == 0, "echo: softer and higher each time");
        const Run overlap = run({ slot(5, QStringLiteral("echo"), { { "Time", 9 }, { "Repeats", 3 } }) }, { { 0, 100, 60 } }, 400);
        check(overlap.notes.size() == 4 && overlap.left == 0 && overlap.doubled == 0, "echo: repeats that overlap take the place of one another");
        check([&] { const Run r = run({ slot(6, QStringLiteral("velocity"), { { "Dynamics", 0 } }) }, { { 0, 10, 60, 0.2f }, { 20, 30, 60, 1.f } }, 100); return r.notes.size() == 2 && r.notes[0].velocity == r.notes[1].velocity; }(), "velocity: all as loud");
        check(keysOf(run({ slot(7, QStringLiteral("range"), { { "Lowest key", 61 }, { "Transpose", 12 } }) }, chord, 200)) == V { 76, 79 }, "key range");
        std::vector<Played> many;
        for (int i = 0; i < 400; ++i) many.push_back({ i * 24.0, i * 24.0 + 12, 60 });
        const Run human = run({ slot(8, QStringLiteral("humanize"), { { "Chance", 0.5f }, { "Late", 30 } }) }, many, 9700);
        const bool late = std::all_of(human.notes.begin(), human.notes.end(), [](const Heard& n) { return n.start % 24 <= 6 && std::abs(n.length - 12) <= 1; });
        check(human.notes.size() > 160 && human.notes.size() < 240 && late && human.left == 0, "humanize: about half of the notes, a little late, as long as they were");
    }

    // ---- However the song is cut ----
    {
        std::vector<NoteSlot> all { slot(11, QStringLiteral("chord")), slot(12, QStringLiteral("strum")), slot(13, QStringLiteral("arpeggiator"), { { "Swing", 0.3f }, { "Octaves", 2 }, { "Length", 1.3f } }), slot(14, QStringLiteral("echo")), slot(15, QStringLiteral("humanize")), slot(16, QStringLiteral("velocity"), { { "Random", 0.2f } }) };
        std::vector<Played> song;
        for (int i = 0; i < 16; ++i) song.push_back({ i * 96.0, i * 96.0 + 90, 60 + i % 5 });
        const Run a = run(all, song, 3000, 128), b = run(all, song, 3000, 1), c = run(all, song, 3000, 0);
        check(a.notes.size() > 100 && a.left == 0 && a.doubled == 0 && same(a, b) && same(a, c), "the same notes however the song is cut, all let go");
        all[2].bypass = true;
        check(run(all, song, 3000).notes.size() != a.notes.size(), "an effect that is off changes nothing");
    }

    // ---- In a project ----
    {
        auto& app = App::get();
        app.newProject(QStringLiteral("halfstar.basic"));
        Project& p = app.project();
        QTemporaryDir dir;
        int track;
        {
            auto g = p.lock();
            p.clear();
            p.tracks.clear();
            p.clips.clear();
            p.patterns.clear();
            p.bpm = 120;
            p.loopStart = 0;
            p.loopEnd = 2 * TICKS_PER_BAR;
            p.looping = true;
            track = p.addTrack(TrackKind::Instrument, InstrumentType::Sampler, QStringLiteral("Keys")).id;
            // The sampler plays the same samples each time; held notes last as long as their key
            std::vector<float> tone(size_t(RATE) * 6);
            for (size_t i = 0; i < tone.size(); ++i) tone[i] = 0.5f * float(std::sin(double(i) * 2 * 3.14159265358979 * 220 / RATE));
            const QString file = dir.filePath(QStringLiteral("tone.wav"));
            SampleCache::writeWav(file, tone.data(), tone.data(), int(tone.size()), int(RATE), 32);
            p.track(track)->samplePath = file;
            p.track(track)->params[SamplerP::OneShot] = 0;
            p.track(track)->params[SamplerP::Release] = 0.05f;
            for (int bar = 0; bar < 2; ++bar) {
                Clip& c = p.addNoteClip(track, bar * TICKS_PER_BAR, TICKS_PER_BAR);
                p.pattern(c.patternId)->notes = { { 0, 192, 60 }, { 0, 192, 64 }, { 192, 96, 67 } };
            }
        }
        const auto edit = [&](const std::function<void(Track&)>& f) { { auto g = p.lock(); f(*p.track(track)); ++p.structureVersion; } app.notifyChanged(true); };
        const auto loud = [](const std::vector<float>& x, double from, double to) { double sum = 0; const size_t a = size_t(from * RATE), b = std::min(x.size(), size_t(to * RATE)); for (size_t i = a; i < b; ++i) sum += double(x[i]) * x[i]; return b > a ? std::sqrt(sum / double(b - a)) : 0.0; };
        app.engine().prepareOffline(float(RATE));
        const auto render = [&] {
            std::vector<float> L, R;
            AudioEngine::ExportOptions opt;
            opt.track = track;
            opt.trackL = &L;
            opt.trackR = &R;
            QString error;
            app.engine().exportSong(opt, nullptr, &error);
            return L;
        };
        const auto plain = render();
        edit([&](Track& t) { t.noteEffects = { slot(p.newId(), QStringLiteral("arpeggiator"), { { "Rate", 3 }, { "Length", 0.2f } }) }; });
        const auto moving = render();
        check(loud(plain, 0.6, 0.95) > 0.01 && loud(moving, 0, 0.1) > 0.01 && loud(moving, 0.5, 0.6) > 0.01 && loud(moving, 0.5, 0.6) > loud(moving, 0.85, 0.99) * 3, "an export plays the arpeggio");
        const auto apart = [](const std::vector<float>& a, const std::vector<float>& b) {
            float most = a.size() == b.size() ? 0.f : 1.f;
            for (size_t i = 0; i < std::min(a.size(), b.size()); ++i) most = std::max(most, std::abs(a[i] - b[i]));
            return most;
        };
        check(apart(moving, render()) == 0, "and always the same one");
        // In a loop, and when the song stops: silence comes back
        app.engine().setPosition(0);
        app.engine().play();
        std::vector<float> out(960);
        std::vector<float> live;
        const auto listen = [&](double seconds) { live.clear(); for (int i = 0; i < int(seconds * RATE / 480); ++i) { app.engine().audioCallback(out.data(), 480); for (size_t k = 0; k < 960; k += 2) live.push_back(out[k]); } };
        listen(9);
        check(loud(live, 8.0, 8.1) > 0.005 && loud(live, 4.0, 4.1) > 0.005, "it goes on when the song loops");
        app.engine().stop();
        listen(6);
        check(loud(live, 5, 6) < 1e-4, "and stops with the song");
        app.engine().liveNote(track, 60, 0.8f, true);
        listen(1.2);
        const bool heard = loud(live, 0.5, 0.6) > 0.005;
        app.engine().liveNote(track, 60, 0, false);
        listen(5);
        check(heard && loud(live, 4, 5) < 1e-4, "it is heard under the hands, the song stopped");
        edit([](Track& t) { const auto& infos = notefx::paramsOf(t.noteEffects[0].type); for (size_t i = 0; i < infos.size(); ++i) if (infos[i].name == QStringLiteral("Hold")) t.noteEffects[0].params[i] = 1; });
        app.engine().liveNote(track, 60, 0.8f, true);
        listen(0.5);
        app.engine().liveNote(track, 60, 0, false);
        listen(6);
        check(loud(live, 5, 6) < 1e-4, "Hold does not play for ever when the song is stopped");
        app.engine().liveNote(track, 60, 0.8f, true);
        listen(0.3);
        edit([](Track& t) { t.noteEffects.clear(); });
        app.engine().liveNote(track, 60, 0, false);
        listen(6);
        check(loud(live, 5, 6) < 1e-4, "no note is left when an effect goes away");

        // Echoes ring after the end of the song
        edit([&](Track& t) { t.noteEffects = { slot(p.newId(), QStringLiteral("echo"), { { "Time", 3 }, { "Repeats", 4 }, { "Fade", 1 } }) }; });
        { auto g = p.lock(); p.pattern(p.clips[1].patternId)->notes = { { 288, 48, 67 } }; }
        check(loud(render(), 4.0, 5.4) > 0.005, "echoes go on after the end of an export");

        // Settings: automation, LFOs, undo, files, copies
        const int uid = p.track(track)->noteEffects.front().uid;
        const QString id = QStringLiteral("nf/%1/%2/1").arg(track).arg(uid);
        ParamRef ref = resolveParam(p, id);
        check(ref.valid() && *ref.value == 4 && ref.label.contains(QStringLiteral("Note echo")), "its settings can be moved like the others");
        const QString key = freeze::fingerprint(p, track);
        ref.setNorm(1);
        check(*ref.value == 12 && freeze::fingerprint(p, track) != key, "a frozen track notices the change");
        app.commit(QStringLiteral("Change"));
        const QString path = dir.filePath(QStringLiteral("a.hstudio"));
        QString error;
        Project read;
        check(p.save(path, &error) && read.load(path, &error) && read.track(track) && read.track(track)->noteEffects.size() == 1 && read.track(track)->noteEffects[0].params == p.track(track)->noteEffects[0].params && read.nextId > uid, "saved with the project");
        const int copy = duplicateTrack(track);
        check(copy && p.track(copy)->noteEffects.size() == 1 && p.track(copy)->noteEffects[0].uid != uid, "copied with its track");
        p.removeTrack(copy);
        QJsonObject json = p.toJson();
        QString text = QString::fromUtf8(QJsonDocument(json).toJson());
        text.replace(QStringLiteral("\"echo\""), QStringLiteral("\"from-elsewhere\""));
        check(read.fromJson(QJsonDocument::fromJson(text.toUtf8()).object()) && read.track(track)->noteEffects.size() == 1 && read.track(track)->noteEffects[0].params.size() == 5, "an effect whose plugin is missing keeps its settings");

        // Written into the clips
        {
            auto g = p.lock();
            Track& t = *p.track(track);
            t.noteEffects = { slot(p.newId(), QStringLiteral("chord"), { { "Chord", 6 } }), slot(p.newId(), QStringLiteral("arpeggiator"), { { "Length", 0.5f } }) };
            std::erase_if(p.clips, [&](const Clip& c) { return c.track == track; });
            Clip& c = p.addNoteClip(track, 0, TICKS_PER_BAR, 96);
            p.pattern(c.patternId)->notes = { { 0, 96, 57 } };
            const int first = c.id;
            p.duplicateClip(first, TICKS_PER_BAR, true);
            Clip& high = p.duplicateClip(first, 2 * TICKS_PER_BAR, true);
            high.transpose = 12;
        }
        app.notifyChanged(true);
        const auto before = render();
        { auto g = p.lock(); check(notefx::write(p, track) == 3, "written into the clips"); }
        app.notifyChanged(true);
        std::vector<int> patterns;
        for (const Clip& c : p.clips) if (c.track == track) patterns.push_back(c.patternId);
        const auto& notes = p.pattern(patterns[0])->notes;
        check(notes.size() == 4 && notes[1].key == 60 && notes[1].start == 24 && notes[1].length == 12 && notes[3].key == 57, "the notes are those of the arpeggio");
        check(patterns[0] == patterns[1] && patterns[2] != patterns[0] && p.pattern(patterns[2])->notes[0].key == 69 && p.track(track)->noteEffects.empty(), "linked clips stay linked, a transposed one gets its own notes");
        const auto after = render();
        fprintf(stderr, "     %.6f apart\n", double(apart(before, after)));
        check(apart(before, after) < 1e-3f && loud(after, 0, 0.05) > 0.01, "and they sound the same");

        // ---- Layers: another instrument on the same notes ----
        const auto alone = render();
        const int keys = track;
        const auto change = [&](const std::function<void(Project&)>& f) { { auto g = p.lock(); f(p); ++p.structureVersion; } app.notifyChanged(true); };
        const int bass = p.addTrack(TrackKind::Instrument, InstrumentType::Sampler, QStringLiteral("After")).id;
        const int layer = addLayer(keys, InstrumentType::Sampler);
        const int second = addLayer(layer, InstrumentType::Sampler);
        check(layers::source(p, layer) == keys && layers::source(p, second) == keys && layers::of(p, keys) == V { layer, second }, "a layer of a layer is a layer of the first track");
        check(p.trackIndex(layer) == p.trackIndex(keys) + 1 && p.trackIndex(second) == p.trackIndex(keys) + 2 && p.trackIndex(bass) == p.trackIndex(keys) + 3, "layers follow their track in the list");
        check(!layers::canFollow(p, keys, layer) && !layers::canFollow(p, layer, layer) && layers::canFollow(p, bass, keys), "no circles");
        const auto dress = [&](int id) { Track& t = *p.track(id); t.samplePath = p.track(keys)->samplePath; t.params = p.track(keys)->params; };
        change([&](Project&) { dress(layer); dress(second); });
        track = layer;
        const auto same = render();
        check(apart(same, alone) < 1e-6f && loud(same, 0, 0.05) > 0.01, "a layer plays the notes of its track");
        track = keys;
        check(apart(render(), alone) < 1e-6f, "which sounds as before");
        change([&](Project& q) { q.track(keys)->muted = true; });
        track = layer;
        check(apart(render(), alone) < 1e-6f, "a layer is heard when its track is muted");
        const QString cold = freeze::fingerprint(p, layer);
        change([&](Project& q) { q.track(keys)->muted = false; q.pattern(patterns[0])->notes[0].key += 5; });
        check(freeze::fingerprint(p, layer) != cold, "a frozen layer notices new notes");
        change([&](Project& q) { q.pattern(patterns[0])->notes[0].key -= 5; });
        check(freeze::fingerprint(p, layer) == cold, "and only that");
        QString frozenError;
        const bool frozen = freeze::track(keys, nullptr, &frozenError);
        const auto cool = render();
        check(frozen && apart(cool, alone) < 1e-6f, "a layer goes on when its track is frozen");
        freeze::thaw(keys);
        change([&](Project& q) { q.track(layer)->noteEffects = { slot(q.newId(), QStringLiteral("range"), { { "Lowest key", 127 } }) }; });
        check(loud(render(), 0, 2) < 1e-5, "its note effects are its own");
        change([&](Project& q) { q.track(layer)->noteEffects.clear(); });

        // Under the hands, and changed in the middle of a note
        change([&](Project& q) { q.track(keys)->volume = 0; q.track(second)->volume = 0; });
        app.engine().liveNote(keys, 60, 0.8f, true);
        listen(0.5);
        const bool both = loud(live, 0.3, 0.5) > 0.005;
        change([&](Project& q) { layers::follow(q, layer, 0); });
        listen(3);
        const bool quiet = loud(live, 2, 3) < 1e-4;
        app.engine().liveNote(keys, 60, 0, false);
        listen(1);
        check(both && quiet, "heard under the hands, no note is left when it stops being a layer");
        change([&](Project& q) { layers::follow(q, layer, keys); q.track(keys)->volume = 0.8f; q.track(second)->volume = 0.8f; });

        // Files, a copy of the notes, a track that goes away
        check(read.fromJson(p.toJson()) && read.track(layer)->notesFrom == keys, "layers are saved");
        read.track(keys)->notesFrom = layer;
        Project mended;
        check(mended.fromJson(read.toJson()) && !(mended.track(keys)->notesFrom && mended.track(layer)->notesFrom), "a file with a circle opens");
        int taken = 0;
        change([&](Project& q) { taken = layers::takeNotes(q, layer, false); });
        track = layer;
        check(taken == 3 && !p.track(layer)->notesFrom && apart(render(), alone) < 1e-6f, "its own copy of the notes sounds the same");
        std::vector<int> own;
        for (const Clip& c : p.clips) if (c.track == layer) own.push_back(c.patternId);
        check(own.size() == 3 && own[0] == own[1] && own[0] != own[2] && own[0] != patterns[0], "linked clips stay linked, away from those they come from");
        change([&](Project& q) { q.removeTrack(keys); });
        check(layers::source(p, second) == 0, "a layer whose track is deleted keeps its instrument");
        track = keys;
    }

    // ---- Presets ----
    int count = 0;
    bool good = true;
    for (const auto& type : Extensions::get().noteEffects) {
        std::set<QString> names;
        for (const ParamInfo& i : type.params) { good &= names.insert(i.name).second && !i.help.isEmpty() && i.def >= i.min && i.def <= i.max; }
        for (const auto& preset : presets::list(type.name)) {
            ++count;
            for (const auto& [n, v] : preset.values) good &= v >= type.params[size_t(n)].min && v <= type.params[size_t(n)].max;
        }
    }
    check(good && Extensions::get().noteEffects.size() >= 8 && count >= 16, "settings and presets are complete");
    fprintf(stderr, failures ? "SELFTEST FAILED\n" : "SELFTEST OK\n");
    App::get().engine().shutdown();
    return failures;
}

} // namespace halfstar
