// The Vocal Chops plugin: the syllables that are found, and how high their instrument really sings
#include "SongSelfTest.h"
#include "ChopBoard.h"
#include "audio/Sample.h"
#include "audio/SampleAnalysis.h"
#include "core/App.h"
#include "core/Arranging.h"

#include <QTemporaryDir>
#include <cmath>
#include <cstdio>

namespace halfstar {

int runChopSelfTest() {
    int failures = 0;
    const auto check = [&](bool ok, const char* what) { fprintf(stderr, "%s %s\n", ok ? "PASS" : "FAIL", what); failures += !ok; };
    constexpr int SR = 48000, BAR = TICKS_PER_BAR;
    QTemporaryDir dir;
    // Five syllables a little out of tune, one that slides, a breath: { begins, lasts, key }
    struct Syllable { double at, length, key; };
    static const Syllable sung[] = { { 0.2, 0.3, 62.3 }, { 0.8, 0.5, 65.3 }, { 1.6, 0.25, 69.3 }, { 2.2, 0.4, 67.3 }, { 3.0, 0.06, 64.3 } };
    const QString voice = dir.filePath(QStringLiteral("Voice.wav")), noise = dir.filePath(QStringLiteral("Noise.wav"));
    {
        std::vector<float> w(size_t(SR * 4), 0.f), n(size_t(SR * 2), 0.f);
        unsigned seed = 3;
        for (float& x : n) { seed = seed * 1664525u + 1013904223u; x = 0.2f * (float(seed >> 8) / 8388608.f - 1); }
        for (const Syllable& s : sung) {
            double phase = 0;
            for (int i = 0; i < int(s.length * SR); ++i) {
                const double t = double(i) / SR;
                phase += 440 * std::pow(2, (s.key - 69) / 12) / SR;
                for (int h = 1; h < 8; ++h) w[size_t(s.at * SR) + size_t(i)] += float(0.25 / h * std::sin(6.283185307 * phase * h) * std::min({ 1.0, t * 80, (s.length - t) * 40 }));
            }
        }
        SampleCache::writeWav(voice, w.data(), w.data(), int(w.size()), SR, 24, nullptr);
        SampleCache::writeWav(noise, n.data(), n.data(), int(n.size()), SR, 24, nullptr);
    }
    {
        const auto c = voice::contourOf(voice);
        const auto all = chops::find(*c, 0, 4), some = chops::find(*c, 0.7, 2), two = chops::find(*c, 0, 4, 2);
        bool right = all.size() == 4;
        for (size_t i = 0; right && i < all.size(); ++i) right &= std::abs(all[i].pitch - sung[i].key) < 0.15 && all[i].from <= sung[i].at + 0.03 && all[i].from > sung[i].at - 0.09 && all[i].to > sung[i].at + sung[i].length - 0.08 && all[i].to < sung[i].at + sung[i].length + 0.08;
        check(right, "the syllables that hold a note, not the one that is too short");
        check(some.size() == 2 && some[0].from >= 0.7 && some[1].to <= 2 && two.size() == 2 && two[0].from < two[1].from, "in the part that is heard, the best ones, in order");
        check(chops::find(*voice::contourOf(noise), 0, 2).empty(), "none in a noise");
    }

    auto& a = App::get();
    Project& p = a.project();
    a.newProject(QStringLiteral("halfstar.basic"));
    a.engine().setRecordingsDir(dir.path());
    const auto song = [&](TimeSignature meter) {
        auto g = p.lock();
        p.clear();
        p.bpm = 120;
        p.meter = meter;
        p.scaleRoot = 9;
        p.scale = ScaleType::Minor;
        p.loopStart = 4 * meter.barTicks();
        p.loopEnd = 8 * meter.barTicks();
        Clip c;
        c.id = p.newId(); c.type = ClipType::Audio; c.track = p.addTrack(TrackKind::Audio, InstrumentType::Sampler, QStringLiteral("Vocals")).id; c.length = 2 * BAR; c.audioPath = voice; c.tempoSync = false;
        p.clips.push_back(c);
        return c.id;
    };
    int clip = song({ 4, 4 });
    a.notifyChanged(true);
    a.commit(QStringLiteral("test"));
    {
        ChopBoard b;
        int opened = 0;
        QObject::connect(&b, &ChopBoard::openRequested, [&] { ++opened; });
        a.selectClip(0);
        b.start();
        check(opened == 0 && !b.write(), "a clip is needed");
        a.selectClip(clip);
        b.start();
        check(opened == 1 && b.chops().size() == 4 && b.chosen() == 1, "the longest one is chosen to begin with");
        const int steps = int(a.history().size());
        check(b.write() && int(a.history().size()) == steps + 1 && p.tracks.size() == 2, "a track, one step of the history");
        const Track t = p.tracks[1];
        const auto notes = arranging::songNotes(p, t.id);
        bool inKey = notes.size() > 6, inside = true;
        double middle = 0;
        for (const Note& n : notes) { inKey &= noteInScale(n.key, 9, ScaleType::Minor); inside &= n.start >= 4 * BAR && n.start + n.length <= 8 * BAR; middle += double(n.key) / double(notes.size()); }
        check(inKey && inside && std::abs(middle - 65) <= 7, "a melody in the key, on the loop section, where the voice is at ease");
        // What is really heard: the root plays in tune, although the singer was not
        {
            auto g = p.lock();
            Pattern* pat = nullptr;
            for (const Clip& c : p.clips) if (c.track == t.id) pat = p.pattern(c.patternId);
            Note n; n.key = 65; n.length = BAR;
            pat->notes = { n };
            p.track(t.id)->params[SamplerP::Loop] = 0;
        }
        a.notifyChanged(true);
        Sample s;
        AudioEngine::ExportOptions o;
        o.part = AudioEngine::ExportOptions::Part::Section;
        o.track = t.id; o.trackL = &s.left; o.trackR = &s.right; o.tailSeconds = 0;
        a.engine().exportSong(o, {}, nullptr);
        s.sampleRate = a.engine().sampleRate();
        for (auto* side : { &s.left, &s.right }) *side = { side->begin() + 4000, side->begin() + 24000 };       // the syllable alone
        const double heard = analysis::note(s);
        fprintf(stderr, "     an F plays %.2f\n", heard);
        check(std::abs(heard - 65) < 0.1, "tuned: an F is an F");
        a.undo();
        check(p.tracks.size() == 1, "undo");
    }
    for (const bool hold : { false, true }) for (const TimeSignature meter : { TimeSignature { 3, 4 }, TimeSignature { 7, 8 } }) {
        clip = song(meter);
        a.notifyChanged(true);
        a.selectClip(clip);
        ChopBoard b;
        b.start();
        b.setProperty("hold", hold);
        b.setProperty("style", 4);
        bool fine = b.write();
        const auto notes = arranging::songNotes(p, p.tracks.back().id);
        for (const Note& n : notes) fine &= n.start < 8 * meter.barTicks() && noteInScale(n.key, 9, ScaleType::Minor);
        check(fine && !notes.empty(), hold ? "long notes that are held, in other time signatures" : "in other time signatures");
    }
    { auto g = p.lock(); p.clear(); }
    a.notifyChanged(true);
    a.engine().stopPreview();
    a.engine().setRecordingsDir({});
    return failures;
}

} // namespace halfstar
