// The Backing Vocals plugin: which notes go with those that are sung, and what is really heard
#include "SongSelfTest.h"
#include "ChoirBoard.h"
#include "audio/Sample.h"
#include "audio/SampleAnalysis.h"
#include "core/App.h"
#include "core/Groups.h"

#include <QTemporaryDir>
#include <cmath>
#include <cstdio>

namespace halfstar {

int runChoirSelfTest() {
    int failures = 0;
    const auto check = [&](bool ok, const char* what) { fprintf(stderr, "%s %s\n", ok ? "PASS" : "FAIL", what); failures += !ok; };
    constexpr int SR = 48000, BAR = TICKS_PER_BAR;
    const songwriter::Key aMinor(9, ScaleType::Minor, true);
    {
        const std::vector<int> am { 57, 60, 64 }, f { 53, 57, 60 }, none;
        check(choir::along(69, 2, aMinor, none) == 72 && choir::along(71, 2, aMinor, none) == 74 && choir::along(72, -5, aMinor, none) == 64 && choir::along(69, 7, aMinor, am) == 81 && choir::along(70, -7, aMinor, am) == 58 && choir::along(70, 0, aMinor, am) == 70, "thirds and sixths of the scale; octaves are octaves");
        check(choir::along(71, 2, aMinor, am) == 76 && choir::along(72, 2, aMinor, am) == 76 && choir::along(76, 2, aMinor, f) == 81, "a note of the chord nearby is preferred");
        Project p;
        p.scale = ScaleType::None;
        std::vector<voice::Sung> sung;
        double at = 0;
        for (const int k : { 62, 66, 69, 67, 66, 64, 62, 73, 74 }) { sung.push_back({ at, at + 0.4, float(k), 0.8f }); at += 0.5; }
        const auto key = choir::keyOf(p, sung);
        check(key.root == 2 && key.steps == songwriter::Key(2, ScaleType::Major, true).steps, "the key that is sung, when the song has none");
    }

    // Four notes, all of them 20 cents too high: A4 C5 E5 B4
    static const double sung[] = { 69, 72, 76, 71 };
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("Voice.wav")), noise = dir.filePath(QStringLiteral("Noise.wav"));
    {
        std::vector<float> w(size_t(SR * 4), 0.f), n(size_t(SR), 0.f);
        unsigned seed = 3;
        for (float& x : n) { seed = seed * 1664525u + 1013904223u; x = 0.2f * (float(seed >> 8) / 8388608.f - 1); }
        for (int k = 0; k < 4; ++k) {
            double phase = 0;
            for (int i = 0; i < int(0.8 * SR); ++i) {
                const double t = double(i) / SR;
                phase += 440 * std::pow(2, (sung[k] + 0.2 - 69) / 12) / SR;
                for (int h = 1; h < 8; ++h) w[size_t(k * SR + i)] += float(0.25 / h * std::sin(6.283185307 * phase * h) * std::min({ 1.0, t * 80, (0.8 - t) * 40 }));
            }
        }
        SampleCache::writeWav(path, w.data(), w.data(), int(w.size()), SR, 24, nullptr);
        SampleCache::writeWav(noise, n.data(), n.data(), int(n.size()), SR, 24, nullptr);
    }
    auto& a = App::get();
    Project& p = a.project();
    a.newProject(QStringLiteral("halfstar.basic"));
    int clip = 0, lead = 0, after = 0;
    {
        auto g = p.lock();
        p.clear();
        p.bpm = 120;
        p.scaleRoot = 9;
        p.scale = ScaleType::Minor;
        lead = p.addTrack(TrackKind::Audio, InstrumentType::Sampler, QStringLiteral("Vocals")).id;
        after = p.addTrack(TrackKind::Instrument, InstrumentType::Sampler, QStringLiteral("Keys")).id;
        p.track(lead)->effects.push_back({});
        p.track(lead)->effects.back().uid = p.newId();
        p.track(lead)->effects.back().bypass = true;
        p.track(lead)->source = after;
        for (int i = 0; i < 2; ++i) {
            Clip c;
            c.id = p.newId(); c.type = ClipType::Audio; c.track = lead; c.start = (1 + 4 * i) * BAR; c.length = 2 * BAR; c.audioPath = path; c.tempoSync = false;
            p.clips.push_back(c);
            if (!i) clip = c.id;
        }
        // Am, then Em: the B of the second bar has an E below, or a G above
        const Clip chords = p.addNoteClip(after, BAR, 2 * BAR, 2 * BAR);
        Pattern* pat = p.pattern(chords.patternId);
        for (const int k : { 57, 60, 64 }) { Note n; n.key = k; n.length = BAR; pat->notes.push_back(n); }
        for (const int k : { 52, 55, 59 }) { Note n; n.key = k; n.start = BAR; n.length = BAR; pat->notes.push_back(n); }
    }
    a.notifyChanged(true);
    a.commit(QStringLiteral("test"));
    const auto clipsOf = [&](int track) { std::vector<Clip> out; for (const Clip& c : p.clips) if (c.track == track) out.push_back(c); return out; };
    const auto keysOf = [](const Clip& c) { std::vector<int> out; for (const VoiceNote& n : c.voice) out.push_back(int(std::lround(n.target + c.pitch - 0.2f))); return out; };
    ChoirBoard b;
    int opened = 0;
    QObject::connect(&b, &ChoirBoard::openRequested, [&] { ++opened; });
    a.selectClip(0);
    b.start();
    check(opened == 0 && !b.write(), "a clip is needed");
    a.selectClip(clip);
    b.start();
    check(opened == 1 && b.clips() == 2 && b.any(), "the window opens");
    const int steps = int(a.history().size());
    check(b.write() && int(a.history().size()) == steps + 1 && p.tracks.size() == 5, "two voices and their group, one step of the history");
    {
        const int group = p.tracks[1].id;
        const auto in = groups::members(p, group);
        check(p.tracks[0].id == lead && p.tracks[1].group && in.size() == 2 && p.tracks[4].id == after, "right under the voice");
        const Track high = *p.track(in[0]), low = *p.track(in[1]);
        const auto up = clipsOf(high.id), down = clipsOf(low.id);
        check(up.size() == 1 && down.size() == 1 && clipsOf(lead).size() == 2 && clipsOf(lead)[0].voice.empty(), "only the clip that was picked, and it stays as it was");
        check(keysOf(up[0]) == std::vector<int>({ 72, 76, 79, 76 }) && keysOf(down[0]) == std::vector<int>({ 60, 64, 67, 64 }), "a third higher and a sixth lower, with the chords");
        bool inKey = true;
        for (const Clip& c : { up[0], down[0] }) for (const int k : keysOf(c)) inKey &= noteInScale(k, 9, ScaleType::Minor);
        check(inKey && !high.source && high.volume < p.track(lead)->volume && high.pan * low.pan < 0 && high.delay != low.delay && high.effects.size() == 1 && high.effects[0].uid != p.track(lead)->effects[0].uid, "in the key, quieter, on both sides, with the effects of the voice");
        // What is really heard on the first note: as far from the keys as the recording, and a third higher
        Sample s;
        AudioEngine::ExportOptions o;
        { auto g = p.lock(); p.loopStart = BAR; p.loopEnd = 3 * BAR; }
        o.part = AudioEngine::ExportOptions::Part::Section;
        o.track = high.id; o.trackL = &s.left; o.trackR = &s.right; o.tailSeconds = 0;
        a.engine().exportSong(o, {}, nullptr);
        s.sampleRate = a.engine().sampleRate();
        for (auto* side : { &s.left, &s.right }) *side = { side->begin() + int(0.1 * s.sampleRate), side->begin() + int(0.7 * s.sampleRate) };
        const double heard = analysis::note(s);
        fprintf(stderr, "     the A is accompanied by %.2f\n", heard);
        check(std::abs(heard - 72.2) < 0.15, "what is heard is a C");
    }
    a.undo();
    check(p.tracks.size() == 2 && p.clips.size() == 3, "undo");
    {
        a.selectClip(clip);
        { auto g = p.lock(); p.clip(clip)->pitch = -3; p.clip(clip)->voice = { { 0, 0.8, 69.2f, 72.2f, 0 } }; }
        b.start();
        for (int i = 0; i < 5; ++i) b.choose(i, false);
        check(!b.any() && !b.write(), "nothing without a voice");
        b.choose(4, true);
        b.setProperty("whole", true);
        check(b.write() && p.tracks.size() == 3 && !p.tracks[1].group && clipsOf(p.tracks[1].id).size() == 2, "a single one, for the whole track, needs no group");
        const auto all = clipsOf(p.tracks[1].id);
        check(all[0].voice.size() == 1 && keysOf(all[0])[0] == 57 && keysOf(all[1])[0] == 57, "from the notes as they were corrected, in a clip that is transposed");
        a.undo();
        b.start();
        b.choose(4, false);
        b.choose(5, true);
        check(b.write() && p.tracks.size() == 5 && p.tracks[2].pan * p.tracks[3].pan < 0 && std::abs(p.tracks[2].pan) > 0.8, "a double, left and right");
    }
    { auto g = p.lock(); Clip* c = p.clip(clip); c->audioPath = noise; c->voice.clear(); }
    a.selectClip(clip);
    opened = 0;
    b.start();
    check(opened == 0, "a noise has nothing to sing");
    { auto g = p.lock(); p.clear(); }
    a.notifyChanged(true);
    return failures;
}

} // namespace halfstar
