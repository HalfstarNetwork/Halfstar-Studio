// Split a Sound: a loop whose drums, bass, chords and voice are known, taken apart and compared with them
#include "SamplingSelfTest.h"
#include "Splitter.h"
#include "audio/Sample.h"
#include "core/App.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QTemporaryDir>
#include <cmath>
#include <cstdio>
#include <functional>
#include <random>

namespace halfstar {

using namespace separation;

namespace {

constexpr float SR = 48000;
constexpr float TAU = 6.2831853f;
constexpr int LENGTH = 6 * 48000;

Stereo made(const std::function<std::pair<float, float>(int)>& at) {
    Stereo s;
    for (int i = 0; i < LENGTH; ++i) { const auto [l, r] = at(i); s.left.push_back(l); s.right.push_back(r); }
    return s;
}
Stereo sum(std::initializer_list<const Stereo*> parts) {
    return made([&](int i) { float l = 0, r = 0; for (const Stereo* p : parts) { l += p->left[size_t(i)]; r += p->right[size_t(i)]; } return std::pair(l, r); });
}
// How much louder what was wanted is than what is wrong, in dB
double likeness(const Stereo& wanted, const Stereo& got) {
    double good = 0, wrong = 0;
    for (size_t i = 0; i < wanted.left.size(); ++i)
        for (const auto& [w, g] : { std::pair(wanted.left[i], got.left[i]), { wanted.right[i], got.right[i] } }) { good += double(w) * w; wrong += double(w - g) * (w - g); }
    return 10 * std::log10(good / std::max(1e-12, wrong));
}
float hz(int key) { return 440 * std::pow(2.f, float(key - 69) / 12); }

} // namespace

int runSplitSelfTest() {
    int failures = 0;
    const auto check = [&](bool ok, const char* what) { fprintf(stderr, "%s %s\n", ok ? "PASS" : "FAIL", what); failures += !ok; };

    std::minstd_rand random(3);
    const auto noise = [&random] { return std::uniform_real_distribution<float>(-1, 1)(random); };
    const Stereo drums = made([&](int i) {
        const int hit = i / 12000;
        const float t = float(i % 12000) / SR;
        const float v = hit % 4 == 0 ? 0.8f * std::sin(TAU * (50 * t + 3.75f * (1 - std::exp(-t * 40)))) * std::exp(-t * 18) + (t < 0.004f ? 0.3f * noise() : 0)
            : hit % 4 == 2 ? 0.5f * noise() * std::exp(-t * 22) : 0.25f * noise() * std::exp(-t * 70);
        return std::pair(v, v);
    });
    const auto envelope = [](int i) { const float t = std::fmod(float(i) / SR, 1.f); return std::min({ 1.f, t * 50, (1 - t) * 50 }) * std::exp(-t * 0.8f); };
    static const int chords[4][3] = { { 57, 60, 64 }, { 53, 57, 60 }, { 55, 59, 62 }, { 52, 55, 59 } };
    const Stereo bass = made([&](int i) { const float v = 0.25f * envelope(i) * std::sin(TAU * hz(chords[i / 48000 % 4][0] - 24) * float(i) / SR); return std::pair(v, v); });
    // Chords on the sides, one note on each
    const Stereo keys = made([&](int i) {
        float side[2] = {};
        for (int n = 0; n < 2; ++n)
            for (int h = 1; h < 8; ++h) side[n] += 0.12f / float(h) * envelope(i) * std::sin(TAU * std::fmod(hz(chords[i / 48000 % 4][n + 1]) * float(h) * float(i) / SR, 1.f));
        return std::pair(side[0], side[1]);
    });
    const Stereo voice = made([&](int i) {
        const float t = float(i) / SR, phase = 311 * t + 0.8f * std::sin(TAU * 5 * t);
        float v = 0;
        for (int h = 1; h < 10; ++h) v += 0.15f / float(h) * std::sin(TAU * std::fmod(phase * float(h), 1.f));
        v *= std::clamp(std::sin(TAU * 0.4f * t) * 4, 0.f, 1.f);
        return std::pair(v, v);
    });
    const auto adds = [](const Stereo& whole, const std::vector<Piece>& parts) {
        float worst = 0;
        for (size_t i = 0; i < whole.left.size(); ++i) {
            float l = whole.left[i], r = whole.right[i];
            for (const Piece& p : parts) { l -= p.sound.left[i]; r -= p.sound.right[i]; }
            worst = std::max({ worst, std::abs(l), std::abs(r) });
        }
        return !parts.empty() && worst < 1e-5f;
    };

    {
        const Stereo notes = sum({ &bass, &keys }), loop = sum({ &drums, &notes });
        const auto two = split(loop, SR, Way::DrumsNotes, {});
        check(two.size() == 2 && adds(loop, two), "drums and notes: together, they are the loop");
        const double d = likeness(drums, two[0].sound), n = likeness(notes, two[1].sound);
        fprintf(stderr, "     drums %.1f dB (%.1f before), notes %.1f dB (%.1f before)\n", d, likeness(drums, loop), n, likeness(notes, loop));
        check(d > 7 && n > 7, "each one is mostly by itself");
        const auto three = split(loop, SR, Way::DrumsBassRest, {});
        check(three.size() == 3 && adds(loop, three), "drums, bass and the rest: together, they are the loop");
        fprintf(stderr, "     bass %.1f dB, the rest %.1f dB\n", likeness(bass, three[1].sound), likeness(keys, three[2].sound));
        check(likeness(bass, three[1].sound) > 6 && likeness(keys, three[2].sound) > 6, "the bass is apart from the chords");
        const auto only = split(drums, SR, Way::DrumsNotes, {}), none = split(keys, SR, Way::DrumsNotes, {});
        check(likeness(drums, only[0].sound) > 8 && likeness(keys, none[1].sound) > 15, "drums alone stay drums, chords alone stay notes");
    }
    {
        const Stereo music = sum({ &drums, &bass, &keys }), song = sum({ &music, &voice });
        const auto parts = split(song, SR, Way::VoiceMusic, {});
        fprintf(stderr, "     voice %.1f dB (%.1f before)\n", likeness(voice, parts[0].sound), likeness(voice, song));
        check(parts.size() == 2 && adds(song, parts) && likeness(voice, parts[0].sound) > 6, "a voice in the middle, out of a song");
        const Stereo wide = sum({ &keys, &voice });
        const auto sides = split(wide, SR, Way::MiddleSides, {});
        fprintf(stderr, "     middle %.1f dB (%.1f before), sides %.1f dB (%.1f before)\n", likeness(voice, sides[0].sound), likeness(voice, wide), likeness(keys, sides[1].sound), likeness(keys, wide));
        check(sides.size() == 2 && adds(wide, sides) && likeness(voice, sides[0].sound) > likeness(voice, wide) + 7 && likeness(keys, sides[1].sound) > likeness(keys, wide) + 7, "the middle and the sides");
        check(isMono(voice) && !isMono(wide), "mono is recognized");
    }
    {
        int asked = 0;
        check(split(drums, SR, Way::DrumsBassRest, [&](double) { return ++asked < 3; }).empty() && asked == 3, "stopped when it is asked");
        double before = 0;
        bool forward = true;
        split(drums, SR, Way::VoiceMusic, [&](double x) { forward &= x >= before && x <= 1; before = x; return true; });
        check(forward && before > 0.9, "the progress only goes forward");
        const Stereo tiny { std::vector<float>(100, 0.5f), std::vector<float>(100, 0.5f) }, silence { std::vector<float>(20000, 0.f), std::vector<float>(20000, 0.f) };
        bool fine = true;
        for (int w = 0; w < int(Way::Count); ++w) for (const Stereo* s : { &tiny, &silence }) for (const float sr : { 44100.f, 96000.f }) {
            const auto p = split(*s, sr, Way(w), {});
            fine &= adds(*s, p);
            for (const Piece& x : p) for (const float v : x.sound.left) fine &= std::isfinite(v);
        }
        check(fine, "sounds that are very short, and silence");
    }

    // The window: from a clip to its tracks
    auto& a = App::get();
    Project& p = a.project();
    QTemporaryDir dir;
    const QString before = dir.filePath(QStringLiteral("Loop.wav")), flat = dir.filePath(QStringLiteral("Flat.wav"));
    const Stereo loop = sum({ &drums, &keys });
    SampleCache::writeWav(before, loop.left.data(), loop.right.data(), LENGTH, int(SR), 24, nullptr);
    SampleCache::writeWav(flat, drums.left.data(), drums.right.data(), LENGTH, int(SR), 24, nullptr);
    a.newProject(QStringLiteral("halfstar.basic"));
    int track = 0, bus = 0, picked = 0;
    {
        auto g = p.lock();
        p.clear();
        bus = p.addTrack(TrackKind::Bus, InstrumentType::Sampler, QStringLiteral("Room")).id;
        Track& t = p.addTrack(TrackKind::Audio, InstrumentType::Sampler, QStringLiteral("Sample"));
        track = t.id;
        t.volume = 0.6f; t.pan = -0.2f; t.delay = -12.f; t.sends = { { bus, 0.3f } };
        p.addTrack(TrackKind::Instrument, InstrumentType::Synth, QStringLiteral("After"));
        for (const auto& [start, offset, file] : { std::tuple(0, 0, before), { 768, 96, before }, { 1536, 0, flat } }) {
            Clip c;
            c.id = p.newId(); c.type = ClipType::Audio; c.track = track; c.start = start; c.length = 384; c.offset = offset; c.audioPath = file; c.sourceBpm = 120; c.gain = 0.9f;
            p.clips.push_back(c);
            if (!picked) picked = c.id;
        }
        ++p.structureVersion;
    }
    a.engine().setRecordingsDir(dir.path());
    a.notifyChanged(true);
    a.commit(QStringLiteral("test"));
    const int steps = int(a.history().size());
    const auto wait = [&](Splitter& s) { QElapsedTimer t; t.start(); while (s.busy() && t.elapsed() < 60000) QCoreApplication::processEvents(QEventLoop::AllEvents, 20); };
    {
        Splitter s;
        a.selectClip(0);
        s.start();
        s.split();
        check(!s.busy(), "nothing to split without a clip");
        a.selectClip(picked);
        s.start();
        s.split();
        check(s.busy() && s.sound() == QStringLiteral("Loop"), "it works in the background");
        wait(s);
        const int at = p.trackIndex(track);
        check(s.problem().isEmpty() && p.tracks.size() == 5 && p.tracks[size_t(at + 1)].name == "Sample drums" && p.tracks[size_t(at + 2)].name == "Sample notes" && p.tracks[size_t(at + 3)].name == "After", "each part has a track, after the first one");
        const Track& t = p.tracks[size_t(at + 1)];
        check(t.volume == 0.6f && t.pan == -0.2f && t.delay == -12.f && t.sends.size() == 1 && t.sends[0].target == bus, "with the same mix and timing");
        int played = 0, muted = 0;
        bool same = true;
        for (const Clip& c : p.clips) {
            if (c.track == track) { muted += c.muted; continue; }
            ++played;
            same &= !c.muted && QFile::exists(c.audioPath) && c.audioPath != before && ((c.start == 0 && c.offset == 0) || (c.start == 768 && c.offset == 96)) && c.gain == 0.9f && c.sourceBpm == 120;
        }
        check(played == 4 && muted == 2 && same, "every clip of the sound, at its place; the original is muted, other sounds are left alone");
        check(int(a.history().size()) == steps + 1, "one step of the history");
        a.undo();
        check(p.tracks.size() == 3 && p.clips.size() == 3 && !p.clips[0].muted, "undo");

        const auto files = QDir(dir.path()).entryList(QDir::Files).size();
        s.start();
        s.split();
        s.cancel();
        wait(s);
        check(p.tracks.size() == 3 && s.problem().isEmpty() && QDir(dir.path()).entryList(QDir::Files).size() == files, "stopped: nothing changes, no file is left");
        s.split();
        { auto g = p.lock(); std::erase_if(p.clips, [&](const Clip& c) { return c.id == picked; }); }
        wait(s);
        check(p.tracks.size() == 3 && !s.problem().isEmpty() && QDir(dir.path()).entryList(QDir::Files).size() == files, "a clip that was deleted in the meantime");
        for (const Clip& c : p.clips) if (c.audioPath == flat) picked = c.id;
        a.selectClip(picked);
        s.start();
        s.setProperty("way", int(Way::MiddleSides));
        s.split();
        wait(s);
        check(p.tracks.size() == 3 && s.problem().contains(QStringLiteral("mono")), "a mono sound has no sides, and it is said");
        s.setProperty("way", 0);
        s.split();
        // Closed while it works: it ends by itself
    }
    QCoreApplication::processEvents();
    check(true, "closed while it works");
    a.engine().setRecordingsDir({});
    return failures;
}

} // namespace halfstar
