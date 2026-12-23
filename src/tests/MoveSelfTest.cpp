// The movements of the Transitions plugin: what is written, and what is heard before and after a part begins
#include "SongSelfTest.h"
#include "TransitionBoard.h"
#include "audio/Sample.h"
#include "core/App.h"

#include <QTemporaryDir>
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace halfstar {

using moves::Move;

int runMoveSelfTest() {
    int failures = 0;
    const auto check = [&](bool ok, const char* what) { fprintf(stderr, "%s %s\n", ok ? "PASS" : "FAIL", what); failures += !ok; };
    constexpr int BAR = TICKS_PER_BAR, SR = 48000;
    auto& a = App::get();
    Project& p = a.project();
    QTemporaryDir dir;
    // Low and high notes that last, 16 bars of two seconds; and one word at the end of the fourth bar
    const QString band = dir.filePath(QStringLiteral("Band.wav")), word = dir.filePath(QStringLiteral("Word.wav"));
    {
        std::vector<float> w(size_t(SR * 32)), v(size_t(SR * 32), 0.f);
        for (size_t i = 0; i < w.size(); ++i) { const double t = double(i) / SR; w[i] = float(0.15 * std::sin(6.283185307 * 60 * t) + 0.15 * std::sin(6.283185307 * 5000 * t)); if (t > 7.6 && t < 7.9) v[i] = float(0.4 * std::sin(6.283185307 * 600 * t)); }
        SampleCache::writeWav(band, w.data(), w.data(), int(w.size()), SR, 24, nullptr);
        SampleCache::writeWav(word, v.data(), v.data(), int(v.size()), SR, 24, nullptr);
    }
    a.newProject(QStringLiteral("halfstar.basic"));
    int music, voice;
    {
        auto g = p.lock();
        p.clear();
        p.bpm = 120;
        p.master.effects.clear();
        music = p.addTrack(TrackKind::Audio, InstrumentType::Sampler, QStringLiteral("Band")).id;
        voice = p.addTrack(TrackKind::Audio, InstrumentType::Sampler, QStringLiteral("Voice")).id;
        for (const auto& [track, file] : { std::pair(music, band), std::pair(voice, word) }) {
            Clip c;
            c.id = p.newId(); c.type = ClipType::Audio; c.track = track; c.length = 16 * BAR; c.audioPath = file; c.tempoSync = false;
            p.clips.push_back(c);
        }
        p.markers = { { 0, "Verse" }, { 4 * BAR, "Chorus" }, { 8 * BAR, "Verse" }, { 12 * BAR, "Chorus" } };
    }
    a.notifyChanged(true);
    a.commit(QStringLiteral("test"));

    Sample heard;
    const auto play = [&](int only) {
        { auto g = p.lock(); p.track(music)->muted = only == voice; p.track(voice)->muted = only == music; }
        a.notifyChanged(true);
        AudioEngine::ExportOptions o;
        o.wavPath = dir.filePath(QStringLiteral("out.wav"));
        o.tailSeconds = 0;
        a.engine().exportSong(o, {}, nullptr);
        heard = *SampleCache::decodeFile(o.wavPath, float(SR));
    };
    // How loud one note is, between two moments in bars
    const auto level = [&](double hz, double from, double to) {
        const size_t i0 = size_t(from * 2 * SR), i1 = std::min(size_t(to * 2 * SR), heard.left.size());
        double re = 0, im = 0;
        for (size_t i = i0; i < i1; ++i) { const double w = 6.283185307 * hz * double(i) / SR; re += double(heard.left[i]) * std::cos(w); im += double(heard.left[i]) * std::sin(w); }
        return 2 * std::hypot(re, im) / double(i1 - i0);
    };
    play(music);
    const double low = level(60, 5, 6), high = level(5000, 5, 6);
    const auto as = [](double x, double wanted) { return std::abs(x / wanted - 1) < 0.06; };
    const auto curves = [&] { return std::count_if(p.clips.begin(), p.clips.end(), [](const Clip& c) { return c.type == ClipType::Automation; }); };
    TransitionBoard b;
    const auto add = [&](Move move, int target, int place, bool everywhere = false) {
        b.start();
        b.setKind(b.sounds() + int(move));
        b.setProperty("target", target);
        b.setPlace(place);
        b.setProperty("everywhere", everywhere);
        return b.add();
    };
    a.selectTrack(music);
    b.start();
    check(b.targets() == QStringList({ "Everything", "Band", "Voice" }) && b.property("target").toInt() == 1 && b.kinds().size() == b.sounds() + int(Move::Count) && b.places().size() == 4, "the picked track moves, or another one, or everything");

    const int steps = int(a.history().size());
    check(add(Move::Open, 1, 1, true) && curves() == 2 && int(a.history().size()) == steps + 1 && p.track(music)->effects.size() == 1, "into every chorus, with one filter, in one step of the history");
    play(music);
    check(level(5000, 0, 1) < 0.1 * high && level(5000, 2, 2.5) < level(5000, 3.5, 3.9) && as(level(5000, 4, 5), high) && as(level(5000, 6, 7), high) && level(5000, 8, 9) < 0.1 * high && as(level(5000, 12.1, 13), high), "the filter opens until each chorus, and is not heard elsewhere");
    check(!add(Move::Open, 1, 1) && !b.problem().isEmpty() && curves() == 2, "never twice at the same place, and it is said");
    a.undo();

    check(add(Move::Thin, 1, 1) && b.problem().isEmpty(), "the bass leaves");
    play(music);
    check(as(level(60, 1, 2), low) && level(60, 3.8, 3.98) < 0.1 * low && as(level(5000, 3.8, 3.98), high) && as(level(60, 4.05, 5), low), "the bass is gone just before the chorus, and back on its first beat");
    a.undo();

    check(add(Move::FadeOut, 0, 4), "a fade out of everything");
    play(music);
    check(as(level(60, 7, 8), low) && level(60, 12, 12.5) < 0.8 * low && level(60, 15.8, 16) < 0.05 * low, "down to silence at the end of the song");
    check(!add(Move::FadeIn, 1, 0) && !b.problem().isEmpty(), "nothing can lead to the first bar");
    a.undo();
    check(add(Move::FadeIn, 1, 2), "a fade in");
    play(music);
    check(as(level(60, 3, 4), low) && level(60, 4.05, 4.3) < 0.2 * low && as(level(60, 8, 9), level(60, 2, 3)), "from silence to its own volume");
    a.undo();

    play(voice);
    const double quiet = level(600, 4, 5);
    check(add(Move::Throw, 2, 1) && p.tracks.size() == 3 && p.track(voice)->sends.size() == 1 && p.track(voice)->sends[0].level == 0, "an echo, on a bus of its own");
    play(voice);
    double after = 0;
    for (double at = 4; at < 5; at += 0.1) after = std::max(after, level(600, at, at + 0.1));
    check(quiet < 0.001 && after > 0.03, "the last word goes on into the chorus");
    check(!add(Move::Throw, 0, 1) && !b.problem().isEmpty(), "not on everything");
    b.start();
    check(!b.targets().contains(QStringLiteral("Echo throws")), "the echo is not sent to itself");
    check(add(Move::Throw, 1, 3) && p.tracks.size() == 3, "another track goes to the same echo");
    a.undo();
    a.undo();

    check(add(Move::Wash, 1, 1) && p.tracks.size() == 3, "into the distance");
    a.undo();
    check(add(Move::Stop, 1, 1) && curves() == 2, "the turntable stops");
    play(music);
    check(as(level(5000, 2, 3.7), high) && level(5000, 3.9, 3.99) < 0.3 * high && as(level(5000, 4.02, 5), high) && as(level(60, 4.02, 5), low), "it slows down, and the chorus begins on time");
    a.undo();
    check(p.tracks.size() == 2 && !curves() && p.track(music)->effects.empty(), "all of it is undone");

    // A volume that was already moved: it comes back to where it was then
    {
        auto g = p.lock();
        Clip c;
        c.id = p.newId(); c.type = ClipType::Automation; c.track = music; c.length = BAR; c.paramId = QStringLiteral("tr/%1/vol").arg(music); c.points = { { 0, 0.4f }, { BAR, 0.4f } };
        p.clips.push_back(c);
    }
    check(add(Move::FadeIn, 1, 2), "over a volume that moves");
    play(music);
    check(as(level(60, 9, 10), level(60, 2, 3)), "it comes back to where it was");
    b.setKind(b.sounds() + int(Move::FadeOut));
    b.start();
    check(b.place() == 4 && b.property("target").toInt() == 0, "a fade out ends the song, also when the window is opened again");
    b.setKind(0);
    check(b.places().size() == 4 && b.place() < 4 && !b.moves(), "a sound does not lead to the end of the song");
    { auto g = p.lock(); p.clear(); }
    a.notifyChanged(true);
    return failures;
}

} // namespace halfstar
