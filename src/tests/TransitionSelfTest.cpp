// The Transitions plugin: what its sounds are like, and where they go
#include "SongSelfTest.h"
#include "TransitionBoard.h"
#include "audio/Sample.h"
#include "core/App.h"

#include <QDir>
#include <QTemporaryDir>
#include <cmath>
#include <cstdio>
#include <set>

namespace halfstar {

using namespace sweeps;

namespace {

float level(const std::vector<float>& v, double from, double to) {
    const size_t a = size_t(from * double(v.size())), b = size_t(to * double(v.size()));
    double sum = 0;
    for (size_t i = a; i < b; ++i) sum += double(v[i]) * v[i];
    return float(std::sqrt(sum / double(std::max<size_t>(1, b - a))));
}
// How high it is: how often it goes through zero, in Hz
float height(const std::vector<float>& v, double from, double to, float rate) {
    const size_t a = size_t(from * double(v.size())), b = size_t(to * double(v.size()));
    int crossings = 0;
    for (size_t i = a + 1; i < b; ++i) crossings += (v[i] >= 0) != (v[i - 1] >= 0);
    return float(crossings) * rate / float(2 * (b - a));
}

} // namespace

int runTransitionSelfTest() {
    int failures = 0;
    const auto check = [&](bool ok, const char* what) { fprintf(stderr, "%s %s\n", ok ? "PASS" : "FAIL", what); failures += !ok; };
    constexpr float SR = 48000;
    constexpr int BAR = TICKS_PER_BAR;

    {
        bool clean = true, exact = true;
        for (int k = 0; k < int(Kind::Count); ++k) for (const double seconds : { 0.05, 0.5, 7.5 }) for (const float rate : { 44100.f, 96000.f }) for (const int key : { 60, 71 }) {
            if (Kind(k) == Kind::Echo) continue;
            const Stereo s = make(Kind(k), seconds, rate, key);
            exact &= s.left.size() == size_t(seconds * rate) && s.right.size() == s.left.size();
            float peak = 0;
            for (const auto* side : { &s.left, &s.right }) for (const float v : *side) { clean &= std::isfinite(v); peak = std::max(peak, std::abs(v)); }
            clean &= peak <= 0.81f && peak > 0.3f && std::abs(s.left.back()) < 0.01f;
        }
        check(exact, "as long as it is asked, to the sample");
        check(clean, "never too loud, and without a click at the end");
        const Stereo rise = make(Kind::Rise, 4, SR, 60), fall = make(Kind::Fall, 4, SR, 60), tone = make(Kind::Tone, 4, SR, 69), hit = make(Kind::Impact, 3, SR, 60);
        check(level(rise.left, 0.8, 0.99) > 4 * level(rise.left, 0.1, 0.3) && height(rise.left, 0.8, 0.99, SR) > 2 * height(rise.left, 0.1, 0.3, SR), "a rise gets louder and higher");
        check(level(fall.left, 0, 0.2) > 4 * level(fall.left, 0.6, 0.8) && height(fall.left, 0, 0.2, SR) > 2 * height(fall.left, 0.6, 0.8, SR), "a fall goes down and away");
        // Where a tone arrives: the loudest frequency around its last tenth of a second
        const auto at = [&](double hz) { double re = 0, im = 0; const size_t n = tone.left.size(), from = n - 6000; for (size_t i = from; i < n - 400; ++i) { re += tone.left[i] * std::cos(6.283185307 * hz * double(i) / SR); im += tone.left[i] * std::sin(6.283185307 * hz * double(i) / SR); } return std::hypot(re, im); };
        check(at(440) > 2 * at(415.3) && at(440) > 2 * at(466.2), "a tone arrives in the key");
        check(level(hit.left, 0, 0.1) > 8 * level(hit.left, 0.8, 0.95) && height(hit.left, 0.3, 0.5, SR) < 900, "an impact is deep, and dies away");
        Stereo click { std::vector<float>(24000, 0.f), std::vector<float>(24000, 0.f) };
        for (int i = 0; i < 24000; ++i) click.left[size_t(i)] = click.right[size_t(i)] = 0.5f * std::sin(6.2831853f * 440 * float(i) / SR) * std::exp(-float(i) / 6000);
        const Stereo echo = reversedEcho(click, 2, SR);
        check(echo.left.size() == 96000 && level(echo.left, 0.8, 0.98) > 5 * level(echo.left, 0.2, 0.4) && std::abs(height(echo.left, 0.8, 0.95, SR) - 440) < 40, "the echo grows, and has the note of its sound");
    }

    auto& a = App::get();
    Project& p = a.project();
    QTemporaryDir dir;
    a.newProject(QStringLiteral("halfstar.basic"));
    a.engine().setRecordingsDir(dir.path());       // a new project has its own
    int keys;
    {
        auto g = p.lock();
        p.clear();
        p.bpm = 120;
        keys = p.addTrack(TrackKind::Instrument, InstrumentType::Synth, QStringLiteral("Keys")).id;
        Note n; n.key = 69; n.length = BAR;
        p.pattern(p.addNoteClip(keys, 8 * BAR, 4 * BAR, BAR).patternId)->notes = { n };
        p.markers = { { 0, "Intro" }, { 4 * BAR, "Chorus" }, { 8 * BAR, "Verse" }, { 12 * BAR, "Chorus" } };
    }
    a.notifyChanged(true);
    a.selectTrack(keys);
    a.commit(QStringLiteral("test"));
    a.engine().setPosition(5 * BAR);
    const auto added = [&] { std::vector<Clip> out; for (const Clip& c : p.clips) if (c.type == ClipType::Audio) out.push_back(c); return out; };
    {
        const int steps = int(a.history().size());
        TransitionBoard b;
        int opened = 0;
        QObject::connect(&b, &TransitionBoard::openRequested, [&] { ++opened; });
        b.start();
        check(opened == 1 && b.places().size() == 4 && b.place() == 2 && b.alike() == 1, "into the part that comes after the playhead");
        b.setPlace(1);
        b.setProperty("everywhere", true);
        check(b.alike() == 2 && b.add(), "into every chorus");
        auto clips = added();
        check(clips.size() == 2 && clips[0].start == 2 * BAR && clips[0].length == 2 * BAR && clips[1].start == 10 * BAR && clips[0].audioPath == clips[1].audioPath, "each one ends where a chorus begins, with the same sound");
        check(p.track(clips[0].track)->name == "Transitions" && int(a.history().size()) == steps + 1 && clips[0].sourceBpm == 120, "on a track of their own, one step of the history");
        const SamplePtr s = SampleCache::instance().get(clips[0].audioPath);
        check(s && std::abs(s->seconds() - 4) < 0.001, "two bars at 120 BPM last four seconds");
        b.setProperty("kind", int(Kind::Impact));
        b.setProperty("everywhere", false);
        check(b.add() && added().back().start == 4 * BAR && added().back().track == clips[0].track, "an impact begins with its part, on the same track when there is room");
        b.setProperty("kind", int(Kind::Tone));
        check(b.add() && added().back().start == 2 * BAR && p.track(added().back().track)->name == "Transitions 2", "on another one when there is none");
        b.setPlace(0);
        const size_t before = added().size();
        check(!b.add() && !b.problem().isEmpty() && added().size() == before, "nothing can lead to the first bar, and it is said");
        b.setProperty("kind", int(Kind::Echo));
        b.setPlace(2);
        check(b.add() && b.problem().isEmpty() && added().back().start == 6 * BAR, "the reversed echo of a track");
        b.setPlace(1);
        check(!b.add() && b.problem().contains(QStringLiteral("Keys")), "a track that is silent there has no echo, and it is said");
        const auto files = QDir(dir.path()).entryList(QDir::Files).size();
        check(files == 4, "no file more than what is used");
        // Over a change of tempo, it still ends where the part begins
        { auto g = p.lock(); p.addTempo({ 11 * BAR, 60, false }); }
        a.notifyChanged(true);
        b.setProperty("kind", int(Kind::Rise));
        b.setPlace(3);
        check(b.add(), "over a change of tempo");
        const SamplePtr slow = SampleCache::instance().get(added().back().audioPath);
        check(slow && std::abs(slow->seconds() - 6) < 0.001 && !added().back().tempoSync, "it is as long as what it covers");
    }
    { auto g = p.lock(); p.markers.clear(); p.tempos.clear(); p.loopStart = 4 * BAR; p.loopEnd = 8 * BAR; }
    {
        TransitionBoard b;
        b.start();
        check(b.places() == QStringList({ "Bar 5", "Bar 9" }) && b.alike() == 0, "a song whose parts have no name: around the loop section");
    }
    a.engine().stopPreview();
    a.engine().setRecordingsDir({});
    return failures;
}

} // namespace halfstar
