// The Variations plugin: what changes, what never does, and only where it is asked
#include "SongSelfTest.h"
#include "VariationBoard.h"
#include "core/App.h"
#include "core/Arranging.h"

#include <cstdio>
#include <set>

namespace halfstar {

using namespace variations;

int runVariationSelfTest() {
    int failures = 0;
    const auto check = [&](bool ok, const char* what) { fprintf(stderr, "%s %s\n", ok ? "PASS" : "FAIL", what); failures += !ok; };
    constexpr int BAR = TICKS_PER_BAR, STEP = TICKS_PER_STEP;
    const auto note = [](int start, int key, int length = TICKS_PER_STEP) { Note n; n.start = start; n.key = key; n.length = length; return n; };

    std::vector<Note> tune, hats, chords;
    for (int i = 0; i < 16; ++i) tune.push_back(note(i * PPQ / 2, 69 + std::vector<int> { 0, 3, 7, 3, 5, 3, 0, -2 }[size_t(i % 8)], PPQ / 2));
    for (int i = 0; i < 16; ++i) hats.push_back(note(i * 2 * STEP, 60));
    for (const int at : { 0, BAR }) for (const int k : { 57, 60, 64 }) chords.push_back(note(at, k, BAR));
    const auto changes = [](const std::vector<Note>& a, const std::vector<Note>& b) { int n = 0; for (const Note& x : b) n += std::find(a.begin(), a.end(), x) == a.end(); return n; };
    {
        bool inside = true, key = true, apart = true, strong = true, again = true, different = true, onChord = true;
        double few = 0, many = 0;
        for (unsigned seed = 1; seed <= 400; ++seed) for (const bool drums : { false, true }) for (const float amount : { 0.1f, 1.f }) {
            const auto& from = drums ? hats : tune;
            const Music m { drums, 9, ScaleType::Minor, BAR, 2 * BAR, drums ? std::vector<Note> {} : chords };
            const auto v = vary(from, m, amount, seed);
            again &= v == vary(from, m, amount, seed);
            (amount < 0.5f ? few : many) += changes(from, v);
            std::set<std::pair<int, int>> once;
            for (const Note& n : v) {
                inside &= n.start >= 0 && n.start < 2 * BAR && n.length > 0 && n.start + n.length <= 2 * BAR && n.velocity > 0 && n.velocity <= 1;
                key &= drums ? n.key == 60 : noteInScale(n.key, 9, ScaleType::Minor);
                apart &= once.insert({ n.start, n.key }).second;
                if (!drums && n.start % PPQ == 0 && std::find(from.begin(), from.end(), n) == from.end() && std::none_of(from.begin(), from.end(), [&](const Note& o) { return o.start == n.start && o.key == n.key; }))
                    onChord &= n.key % 12 == 9 || n.key % 12 == 0 || n.key % 12 == 4;
            }
            for (const int at : { 0, BAR }) strong &= std::any_of(v.begin(), v.end(), [&](const Note& n) { return n.start == at && n.key == from[0].key; });
            if (amount == 1.f) different &= v != from;
        }
        check(inside, "notes stay in the pattern");
        check(key && apart, "in the key, and never two of the same at once");
        check(onChord, "what is new on a beat belongs to the chord that is heard");
        check(strong, "the first note of each bar stays");
        check(again, "the same number gives the same variation");
        fprintf(stderr, "     %.1f notes change, up to %.1f\n", few / 800, many / 800);
        check(different && few / 800 > 0.4 && many > 4 * few, "a little, or a lot");
    }
    {
        // Without a scale, no note that was not played; notes that are aside or silent do not move
        std::vector<Note> some = tune;
        some.push_back(note(3 * BAR, 40));
        some.push_back(note(STEP, 41));
        some.back().mute = true;
        bool same = true, kept = true;
        for (unsigned seed = 1; seed < 200; ++seed) {
            const auto v = vary(some, { false, 0, ScaleType::None, BAR, 2 * BAR, {} }, 1, seed);
            for (const Note& n : v) if (n.key > 41) same &= std::any_of(tune.begin(), tune.end(), [&](const Note& o) { return o.key % 12 == n.key % 12; });
            kept &= std::count(v.begin(), v.end(), some[some.size() - 2]) == 1 && std::count(v.begin(), v.end(), some.back()) == 1;
        }
        check(same && kept, "a song without a key: only the notes that it has");
        check(vary({}, {}, 1, 1).empty() && vary({ note(0, 60) }, {}, 1, 1).size() >= 1, "nothing, or one note");
    }

    // In a song: the second time only
    auto& a = App::get();
    Project& p = a.project();
    a.newProject(QStringLiteral("halfstar.basic"));
    int lead, hat;
    {
        auto g = p.lock();
        p.clear();
        p.scaleRoot = 9;
        p.scale = ScaleType::Minor;
        lead = p.addTrack(TrackKind::Instrument, InstrumentType::Synth, QStringLiteral("Lead")).id;
        p.pattern(p.addNoteClip(lead, 0, 8 * BAR, 2 * BAR).patternId)->notes = tune;        // it repeats four times
        hat = p.addTrack(TrackKind::Instrument, InstrumentType::Sampler, QStringLiteral("Hi-hat")).id;
        p.pattern(p.addNoteClip(hat, 0, 4 * BAR, 2 * BAR).patternId)->notes = hats;
        p.duplicateClip(p.clips.back().id, 4 * BAR);                                        // a linked copy
        p.loopStart = 4 * BAR;
        p.loopEnd = 8 * BAR;
    }
    a.notifyChanged(true);
    a.selectTrack(lead);
    a.commit(QStringLiteral("test"));
    const auto between = [&](int track, int from, int to) { std::vector<Note> out; for (Note n : arranging::songNotes(p, track)) if (n.start >= from && n.start < to) { n.start -= from; out.push_back(n); } return out; };
    const auto leadBefore = between(lead, 0, 4 * BAR), hatBefore = between(hat, 0, 4 * BAR);
    const QJsonObject before = p.toJson();
    const int steps = int(a.history().size());
    {
        VariationBoard b;
        int closed = 0;
        QObject::connect(&b, &VariationBoard::closeRequested, [&] { ++closed; });
        b.start();
        b.setAmount(1);
        const auto first = between(lead, 4 * BAR, 8 * BAR);
        check(b.tracks().size() == 2 && first != leadBefore && between(lead, 0, 4 * BAR) == leadBefore, "the bars that are chosen change, those before do not");
        check(between(hat, 4 * BAR, 8 * BAR) == hatBefore, "nor the other tracks");
        b.toggleTrack(hat);
        check(between(hat, 4 * BAR, 8 * BAR) != hatBefore && between(hat, 0, 4 * BAR) == hatBefore, "until they are chosen, and without their linked copies");
        b.another(1);
        check(between(lead, 4 * BAR, 8 * BAR) != first && b.number() == 2, "another one");
        b.another(-1);
        check(between(lead, 4 * BAR, 8 * BAR) == first, "and back to the one before");
        b.cancel();
        QJsonObject now = p.toJson();
        for (const char* id : { "nextId" }) now[QLatin1String(id)] = before[QLatin1String(id)];
        check(now == before && int(a.history().size()) == steps && closed == 1, "closed without a yes: the song is as it was");
        // Something else is done while it is open: a shortcut, somebody in a session
        b.start();
        b.setAmount(1);
        { auto g = p.lock(); p.looping = !p.looping; p.addNoteClip(hat, 20 * BAR, BAR); }
        a.commit(QStringLiteral("Elsewhere"));
        b.cancel();
        check(between(lead, 4 * BAR, 8 * BAR) == leadBefore && p.clips.back().start == 20 * BAR, "what was done elsewhere meanwhile is kept, and only that");
        a.undo();
        a.undo();
        check(p.toJson()["clips"] == before["clips"] && between(lead, 4 * BAR, 8 * BAR) == leadBefore, "and it is undone like anything else");
        a.redo();
        a.redo();
        a.undo();
        a.undo();
        const int now2 = a.historyIndex();
        b.start();
        b.setAmount(1);
        b.accept();
        const auto kept = between(lead, 4 * BAR, 8 * BAR);
        check(kept != leadBefore && a.historyIndex() == now2 + 1, "kept, one step of the history");
        b.cancel();
        check(between(lead, 4 * BAR, 8 * BAR) == kept, "for good");
        a.undo();
        check(between(lead, 4 * BAR, 8 * BAR) == leadBefore, "undo");
        { auto g = p.lock(); p.loopStart = 40 * BAR; p.loopEnd = 44 * BAR; }
        b.start();
        b.another(1);
        check(b.tracks().isEmpty(), "no note there, nothing to vary");
    }
    return failures;
}

} // namespace halfstar
