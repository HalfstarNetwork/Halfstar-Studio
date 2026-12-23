#include "SamplingSelfTest.h"
#include "Transcription.h"
#include "audio/DrumPads.h"
#include "audio/SampleAnalysis.h"
#include "audio/SampleEdit.h"
#include "audio/Voice.h"
#include "core/App.h"
#include "core/Arranging.h"
#include "core/DrumTuning.h"
#include "core/Extensions.h"
#include "core/Modulation.h"
#include "core/OwnKits.h"
#include "core/Pads.h"
#include "core/PluginManager.h"
#include "core/ProjectDoc.h"
#include "core/Sampling.h"
#include "core/Warp.h"
#include "core/SoundIndex.h"

#include <QCoreApplication>
#include <QDirIterator>
#include <QFileInfo>
#include <QElapsedTimer>
#include <QFile>
#include <QTemporaryDir>
#include <QThread>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <functional>
#include <set>

namespace halfstar {

namespace {

constexpr float kRate = 48000.f;

int failures = 0;
void check(bool ok, const char* what) { fprintf(stderr, "%s %s\n", ok ? "PASS" : "FAIL", what); failures += !ok; }

std::shared_ptr<Sample> sound(double seconds, const std::function<double(double)>& wave) {
    auto s = std::make_shared<Sample>();
    s->sampleRate = kRate;
    for (int i = 0; i < int(std::lround(seconds * kRate)); ++i) s->left.push_back(float(wave(i / double(kRate))));
    s->right = s->left;
    s->computePeaks();
    return s;
}

double sine(double hz, double t) { return std::sin(2 * M_PI * hz * t); }
double hz(double key) { return 440.0 * std::pow(2.0, (key - 69) / 12); }

// A held chord, each note with a few harmonics
double chord(std::initializer_list<int> keys, double t) {
    double v = 0;
    for (const int k : keys) for (int h = 1; h <= 4; ++h) v += sine(hz(k) * h, t) / (h * h);
    return v * 0.1;
}

struct Played { std::vector<float> wave; bool ended = false; };

// One note of a sampler, held for a while then released
Played play(const Track& t, SamplePtr s, double held, double total, int key = 60) {
    SamplerInstrument sampler;
    sampler.prepare(kRate);
    sampler.setSample(std::move(s));
    Played out;
    constexpr int kBlock = 128;
    const int blocks = int(total * kRate / kBlock), off = int(held * kRate / kBlock);
    for (int b = 0; b < blocks; ++b) {
        std::vector<float> l(kBlock, 0.f), r(kBlock, 0.f);
        std::vector<NoteEvent> events;
        if (b == 0) events.push_back({ 0, true, key, 1.f, false, 1 });
        if (b == off) events.push_back({ 0, false, key, 0.f, false, 1 });
        sampler.process(l.data(), r.data(), kBlock, events, t);
        out.wave.insert(out.wave.end(), l.begin(), l.end());
    }
    out.ended = sampler.isSilent();
    return out;
}

float loudest(const std::vector<float>& v, double from, double to) {
    float m = 0;
    for (size_t i = size_t(from * kRate); i < std::min(v.size(), size_t(to * kRate)); ++i) m = std::max(m, std::abs(v[i]));
    return m;
}
// The largest jump between two samples: a click is many times that of the wave itself
float jump(const std::vector<float>& v, double from, double to) {
    float m = 0;
    for (size_t i = size_t(from * kRate) + 1; i < std::min(v.size(), size_t(to * kRate)); ++i) m = std::max(m, std::abs(v[i] - v[i - 1]));
    return m;
}

void hearing() {
    // Our own loops say their tempo in their name
    int loops = 0, right = 0;
    for (const auto& plugin : PluginManager::instance().plugins()) {
        QDirIterator it(plugin.contentDir(QStringLiteral("Sounds")), { QStringLiteral("*BPM.wav") }, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString path = it.next();
            const auto s = SampleCache::decodeFile(path, kRate);
            const double real = SampleCache::bpmInName(path);
            if (!s || real <= 0) continue;
            const double heard = analysis::tempo(*s, real).bpm;
            ++loops;
            if (std::abs(heard - real) < 0.5) ++right;
            else fprintf(stderr, "     %s: %.2f\n", qPrintable(path.section(QLatin1Char('/'), -1)), heard);
        }
    }
    fprintf(stderr, "     tempo of %d loops out of %d\n", right, loops);
    check(loops >= 20 && right >= loops * 9 / 10, "the tempo of loops is heard");

    const auto beat = sound(8.0, [](double t) { const double in = std::fmod(t, 60.0 / 93.0); return sine(60, t) * std::exp(-in * 25); });
    check(std::abs(analysis::tempo(*beat, 100).bpm - 93) < 1.0, "the tempo of a recording that is not cut on its beats");
    const auto one = sound(3.0, [](double t) { return sine(55, t) * std::exp(-t * 2); });
    check(analysis::tempo(*one).bpm == 0 && analysis::loopTempo(*one, 137) == 0, "a single hit has no tempo");

    const auto minor = sound(8.0, [](double t) {
        switch (int(t / 2)) { case 0: return chord({ 57, 60, 64 }, t); case 1: return chord({ 50, 57, 62, 65 }, t); case 2: return chord({ 52, 59, 64, 67 }, t); default: return chord({ 45, 57, 60, 64 }, t); }
    });
    const auto k = analysis::key(*minor);
    check(k.root == 9 && k.scale == ScaleType::Minor, "a progression in A minor");
    check(analysis::semitonesTo(k, 0, ScaleType::Major) == 0 && analysis::semitonesTo(k, 11, ScaleType::Minor) == 2 && analysis::semitonesTo(k, 7, ScaleType::HarmonicMinor) == -2, "from one key to another");
    unsigned seed = 1;
    const auto noise = sound(2.0, [&](double) { seed = seed * 1664525u + 1013904223u; return int(seed) / 2147483648.0 * 0.3; });
    check(!analysis::key(*noise).valid() && analysis::note(*noise) < 0, "noise has no key and no note");

    bool ok = true;
    for (const double key : { 28.0, 36.3, 57.0, 69.25, 81.0 }) {
        const auto s = sound(1.0, [&](double t) { return (sine(hz(key), t) + 0.6 * sine(2 * hz(key), t) + 0.4 * sine(3 * hz(key), t)) * 0.4 * std::exp(-t); });
        const double heard = analysis::note(*s);
        if (std::abs(heard - key) > 0.05) { ok = false; fprintf(stderr, "     %.2f heard as %.2f\n", key, heard); }
    }
    check(ok, "the note of a sound, to a few cents");
}

void sampler() {
    Project p;
    Track& t = p.addTrack(TrackKind::Instrument, InstrumentType::Sampler, QStringLiteral("Sampler"));
    // 220 Hz for a second, whose loop does not fall on a whole number of waves
    const auto s = sound(1.0, [](double x) { return 0.5 * sine(220.3, x); });
    const float smooth = 0.5f * float(2 * M_PI * 220.3 / kRate) * 1.3f;
    t.params[SamplerP::OneShot] = 1;
    check(play(t, s, 0.1, 1.5).ended && loudest(play(t, s, 0.1, 1.5).wave, 0.5, 0.9) > 0.4f, "a one-shot plays to its end");
    t.params[SamplerP::End] = 0.3f;
    Played short_ = play(t, s, 0.1, 1.0);
    check(short_.ended && loudest(short_.wave, 0.31, 1.0) == 0.f && loudest(short_.wave, 0.1, 0.29) > 0.4f, "End stops the sound");
    check(jump(short_.wave, 0.01, 1.0) < smooth * 1.5f, "without a click");

    t.params[SamplerP::End] = 0.83f;
    t.params[SamplerP::Loop] = 1;
    t.params[SamplerP::LoopStart] = 0.4f;
    t.params[SamplerP::Crossfade] = 0.1f;
    const Played held = play(t, s, 5.0, 6.0);
    check(loudest(held.wave, 4.0, 4.9) > 0.3f, "a loop plays for as long as the note, even one-shot");
    check(held.ended && loudest(held.wave, 5.5, 6.0) < 1e-3f, "and stops with it");
    check(jump(held.wave, 0.01, 4.9) < smooth * 1.2f, "the crossfade hides the loop");
    t.params[SamplerP::Crossfade] = 0;
    check(jump(play(t, s, 5.0, 6.0).wave, 0.01, 4.9) > smooth * 1.2f, "which clicks without it (the test hears clicks)");
    t.params[SamplerP::Loop] = 2;
    const Played both = play(t, s, 5.0, 6.0);
    check(loudest(both.wave, 4.0, 4.9) > 0.4f && jump(both.wave, 0.01, 4.9) < smooth * 1.2f && both.ended, "back and forth");
    t.params[SamplerP::Reverse] = 1;
    t.params[SamplerP::Loop] = 1;
    t.params[SamplerP::Crossfade] = 0.1f;
    const Played back = play(t, s, 5.0, 6.0);
    check(loudest(back.wave, 4.0, 4.9) > 0.3f && jump(back.wave, 0.01, 4.9) < smooth * 1.2f && back.ended, "a loop played backwards");

    // Whatever the settings and the key, it never reads outside the sound nor lasts forever
    bool ok = true;
    unsigned seed = 7;
    auto random = [&] { seed = seed * 1664525u + 1013904223u; return float(seed >> 8) / 16777216.f; };
    const auto& infos = instrumentParams(InstrumentType::Sampler);
    const auto tiny = sound(0.01, [](double x) { return sine(300, x); });
    for (int i = 0; i < 600; ++i) {
        for (size_t n = 0; n < infos.size(); ++n) t.params[n] = infos[n].toValue(random());
        t.params[SamplerP::Release] = 0.05f;
        t.slicePoints = t.params[SamplerP::Slices] >= 0.5f ? std::vector<float> { 0.f, random() } : std::vector<float> {};
        const Played r = play(t, i % 3 ? s : tiny, 0.05, i % 3 ? 0.12 : 0.4, int(random() * 127));
        for (const float v : r.wave) ok &= std::isfinite(v) && std::abs(v) < 8.f;
        if (!(i % 3) && t.params[SamplerP::Loop] >= 0.5f) ok &= r.ended;
    }
    check(ok, "random settings");
}

void editing() {
    QTemporaryDir dir;
    const auto s = sound(1.0, [](double t) { return t < 0.25 || t > 0.75 ? 0.0 : 0.25 * sine(200, t) * (t < 0.5 ? 1 : 0.5); });
    const auto part = edit::heardPart(*s);
    check(std::abs(part.first - 0.247) < 0.003 && std::abs(part.second - 0.753) < 0.003, "the silence around a sound");
    const auto cut = edit::crop(*s, part.first, part.second);
    check(std::abs(cut->seconds() - 0.506) < 0.003, "crop");
    check(std::abs(edit::peak(*edit::normalize(*s)) - 0.98f) < 1e-3f, "normalize");
    const auto back = edit::reverse(*s);
    check(back->frames() == s->frames() && back->left[100] == s->left[size_t(s->frames() - 101)], "reverse");
    QString err;
    const QString first = edit::save(*cut, QStringLiteral("/somewhere/Kick.wav"), dir.path(), &err), second = edit::save(*cut, first, dir.path(), &err);
    check(first.endsWith(QStringLiteral("/Kick edit.wav")) && second.endsWith(QStringLiteral("/Kick edit 2.wav")) && QFile::exists(first) && QFile::exists(second), "edited sounds get a file of their own");
    const auto read = SampleCache::decodeFile(second, kRate);
    check(read && std::abs(read->frames() - cut->frames()) <= 1, "that can be read");
}

void project() {
    Project p;
    p.bpm = 140;
    const int audio = p.addTrack(TrackKind::Audio, InstrumentType::Sampler, QStringLiteral("Break")).id;
    // A two-bar loop at 90 BPM, of which the clip plays the second bar
    const double seconds = 8 * 60.0 / 90;
    Clip c;
    c.id = p.newId();
    c.type = ClipType::Audio;
    c.track = audio;
    c.start = 4 * TICKS_PER_BAR;
    c.length = c.offset = TICKS_PER_BAR;
    c.sourceBpm = 90;
    c.audioPath = QStringLiteral("Break.wav");
    p.clips.push_back(c);
    std::vector<float> slices;
    for (int i = 0; i < 8; ++i) slices.push_back(float(i) / 8);
    check(sampling::sourceTicks(c, seconds, p.bpm) == 2 * TICKS_PER_BAR, "length of a loop in time with the project");
    const int track = sampling::clipToSampler(p, c.id, slices, seconds);
    const Clip* n = nullptr;
    for (const auto& x : p.clips) if (x.track == track) n = &x;
    const Pattern* pat = n ? p.pattern(n->patternId) : nullptr;
    check(pat && n->start == c.start && n->length == c.length && pat->notes.size() == 4 && pat->notes[1].start == PPQ && pat->notes[3].key == 63 && p.clip(c.id)->muted, "a clip becomes a sampler with its notes");
    Project q;
    check(q.fromJson(p.toJson()) && q.track(track) && q.track(track)->slicePoints.size() == 4 && int(q.track(track)->params[SamplerP::Slices]) == sampling::BY_HAND, "slices placed by hand are saved");

    Clip half = c;
    sampling::setClipTempo(half, 45);
    check(half.length == TICKS_PER_BAR / 2 && half.offset == TICKS_PER_BAR / 2 && half.sourceBpm == 45, "half the tempo plays the same part of the loop");
    Clip back = c;
    back.offset = 0;
    back.fadeIn = 24;
    sampling::reverseClip(back, QStringLiteral("Break edit.wav"), seconds, p.bpm);
    check(back.offset == TICKS_PER_BAR && back.fadeOut == 24 && back.fadeIn == 0, "a reversed clip plays the same part");

    const auto steps = sampling::sliceNotes(slices, 1.0, 0, 60);
    check(steps.size() == 8 && steps[2].start == 2 * TICKS_PER_STEP && steps[2].length == TICKS_PER_STEP, "slices without a tempo: one per step");

    // Tuning: what was written is heard the same
    const int keys = p.addTrack(TrackKind::Instrument, InstrumentType::Sampler, QStringLiteral("Bell")).id;
    const int clip = p.addNoteClip(keys, 0, TICKS_PER_BAR).id;
    Note played;
    played.key = 60;
    p.pattern(p.clip(clip)->patternId)->notes = { played };
    sampling::tuneTo(p, keys, 45.2);    // A, 20 cents sharp
    const Track* bell = p.track(keys);
    check(int(bell->params[SamplerP::RootKey]) == 57 && std::abs(bell->params[SamplerP::Fine] + 20) < 0.1f && p.pattern(p.clip(clip)->patternId)->notes[0].key == 57, "the sampler is tuned and its notes follow");

    // Projects from before these settings existed
    QJsonObject old = p.toJson();
    QJsonArray tracks = old["tracks"].toArray();
    QJsonObject t = tracks[tracks.size() - 1].toObject();
    QJsonArray params = t["params"].toArray();
    while (params.size() > SamplerP::RootKey + 1) params.removeLast();
    t["params"] = params;
    tracks[tracks.size() - 1] = t;
    old["tracks"] = tracks;
    check(q.fromJson(old) && q.track(keys)->params.size() == size_t(SamplerP::Count) && q.track(keys)->params[SamplerP::End] == 1.f && q.track(keys)->params[SamplerP::Loop] == 0.f, "samplers of older projects are unchanged");
}

void transcription() {
    using namespace transcriber;
    // A voice: harmonics, vibrato, slides, and a singer who is a third of a semitone low
    struct Sung { double start, end; int key; };
    static const std::vector<Sung> song = { { 0.5, 1.0, 60 }, { 1.0, 1.5, 62 }, { 1.5, 2.0, 64 }, { 2.0, 2.5, 64 }, { 2.5, 3.5, 67 }, { 4.0, 4.5, 65 }, { 4.5, 4.75, 64 }, { 4.75, 5.0, 62 }, { 5.0, 6.0, 60 } };
    double phase = 0, now = 60;
    const auto voice = sound(6.5, [&](double t) {
        double v = 0;
        for (const Sung& n : song) {
            if (t < n.start || t >= n.end) continue;
            now += (n.key - now) / (0.012 * kRate);
            phase += hz(now - 0.33 + 0.25 * std::sin(2 * M_PI * 5.5 * t)) / kRate;
            const double g = std::min({ 1.0, (t - n.start) / 0.02, (n.end - t) / 0.03 });
            for (int h = 1; h < 8; ++h) v += 0.2 * g * std::sin(2 * M_PI * phase * h) / h;
        }
        return v;
    });
    // One of its notes is moved: the others do not change, and it keeps its place
    {
        const auto mono = voice->left;
        const auto c = voice::contour(mono, kRate);
        const auto sung = voice::notes(c);
        std::vector<VoiceNote> wanted;
        for (const auto& n : sung) wanted.push_back({ n.from, n.to, n.pitch, n.pitch, 0 });
        check(wanted.size() >= 4, "the notes of a voice are found");
        const auto same = voice::retuned(*voice, c, wanted);
        check(same->left == voice->left, "nothing moved: nothing changes");
        for (const float by : { 2.f, -3.f, 7.f, -5.f }) {
            auto moved = wanted;
            moved[1].target += by;
            const auto out = voice::retuned(*voice, c, moved);
            const auto now = voice::contour(out->left, kRate);
            const double middle = (moved[1].from + moved[1].to) / 2;
            float off = 0, others = 0;
            double before = 0, after = 0;
            for (double t = moved[1].from + 0.06; t < moved[1].to - 0.06; t += 0.01) off = std::max(off, std::abs(now.at(t) - c.at(t) - by));
            for (size_t i = 0; i < mono.size(); ++i) {
                const double t = double(i) / kRate;
                if (t > moved[1].from - 0.05 && t < moved[1].to + 0.05) { before += mono[i] * mono[i]; after += out->left[i] * out->left[i]; }
                else others = std::max(others, std::abs(out->left[i] - mono[i]));
            }
            float highest = 0;
            for (const float x : out->left) highest = std::max(highest, std::abs(x));
            fprintf(stderr, "     moved by %+.0f: %.2f semitones off, level %+.1f dB, around %.4f\n", double(by), double(off), 10 * std::log10(after / before), double(others));
            check(off < 0.35f && now.at(middle) > 0, "a note goes where it is wanted");
            check(std::abs(10 * std::log10(after / before)) < 2.5 && highest < 1.5f, "as loud as it was");
        }
        // The longest note, without its vibrato
        size_t longest = 0;
        for (size_t i = 0; i < wanted.size(); ++i) if (wanted[i].to - wanted[i].from > wanted[longest].to - wanted[longest].from) longest = i;
        auto steady = wanted;
        steady[longest].steady = 1;
        const auto now = voice::contour(voice::retuned(*voice, c, steady)->left, kRate);
        float was = 0, is = 0;
        for (double t = steady[longest].from + 0.08; t < steady[longest].to - 0.08; t += 0.01) { was = std::max(was, std::abs(c.at(t) - steady[longest].pitch)); is = std::max(is, std::abs(now.at(t) - steady[longest].pitch)); }
        fprintf(stderr, "     vibrato: %.2f semitones, then %.2f\n", double(was), double(is));
        check(is < 0.15f && is < was, "or made steady");
    }
    const auto heard = melody(voice->left, kRate);
    Place place;                        // 120 BPM: a second is two beats
    place.length = 4 * TICKS_PER_BAR;
    place.grid = TICKS_PER_STEP;
    const auto notes = melodyNotes(heard, place);
    bool ok = notes.size() == song.size();
    for (size_t i = 0; ok && i < notes.size(); ++i) ok = notes[i].key == song[i].key && notes[i].start == int(song[i].start * 192) && std::abs(notes[i].length - (song[i].end - song[i].start) * 192) <= TICKS_PER_STEP;
    check(ok, "a melody that was sung becomes notes");
    if (!ok) for (const Note& n : notes) fprintf(stderr, "     %d at %d, %d long\n", n.key, n.start, n.length);
    place.scaleRoot = 0;
    place.scale = ScaleType::MinorPentatonic;   // C Eb F G Bb
    ok = true;
    for (const Note& n : melodyNotes(heard, place)) ok &= noteInScale(n.key, 0, ScaleType::MinorPentatonic);
    check(ok, "in the key of the project");
    place.length = TICKS_PER_BAR;
    ok = true;
    int end = 0;
    for (const Note& n : melodyNotes(heard, place)) { ok &= n.start >= end && n.length > 0 && n.start + n.length <= place.length; end = n.start + n.length; }
    check(ok && end > 0, "inside the clip, one at a time");
    check(melody(sound(2.0, [](double) { return 0.0; })->left, kRate).empty() && drums(sound(2.0, [](double) { return 0.0; })->left, kRate).empty(), "nothing in silence");

    // One of our own breaks, whose steps are known: kick X......x..X....., snare ....X.......X..o
    const auto* pack = PluginManager::instance().find(QStringLiteral("HalfstarBoomBapPack"));
    const auto s = pack ? SampleCache::decodeFile(pack->contentDir(QStringLiteral("Sounds/Loops/Boom Bap Break 84 BPM.wav")), kRate) : nullptr;
    check(s != nullptr, "a break to listen to");
    if (!s) return;
    std::vector<float> mono(s->left);
    for (size_t i = 0; i < mono.size(); ++i) mono[i] = 0.5f * (mono[i] + s->right[i]);
    Place at;
    at.ticksPerSecond = 84 / 60.0 * PPQ;
    at.length = 2 * TICKS_PER_BAR;
    at.grid = TICKS_PER_STEP;
    auto steps = [&](Drum d) { std::vector<int> l; for (const Note& n : drumNotes(drums(mono, kRate), d, 60, at)) l.push_back(n.start / TICKS_PER_STEP); return l; };
    check(steps(Drum::Kick) == std::vector<int>({ 0, 2, 10, 16, 18, 23, 26 }) && steps(Drum::Snare) == std::vector<int>({ 4, 12, 20, 28 }), "the kicks and the snares of a break are found");
}

void drumPads() {
    check(pads::role("HiHat Open 01") == "openhat" && pads::role("Open Hi-Hat") == "openhat" && pads::role("Hi-hat") == "hat", "open hi-hats are known by their names");
    Project p;
    const int id = p.addTrack(TrackKind::Instrument, InstrumentType::DrumPads, QStringLiteral("Drums")).id;
    const auto kits = pads::kits();
    check(kits.size() >= 8, "sound packs make kits");
    if (kits.isEmpty()) return;
    bool ok = true;
    for (const auto& k : kits) {
        pads::loadKit(*p.track(id), k.plugin);
        const Track& t = *p.track(id);
        ok &= pads::role(pads::name(t, 0)) == QStringLiteral("kick") && pads::role(pads::name(t, 6)) == QStringLiteral("hat");
        for (int i = 0; i < pads::COUNT; ++i) if (const QString f = pads::path(t, i); !f.isEmpty()) ok &= QFile::exists(f);
    }
    check(ok, "every kit has its kick on C3 and its hi-hat on F#3");
    pads::loadKit(*p.track(id), kits.front().plugin);

    // Kits of your own
    {
        QTemporaryDir dir;
        const auto put = [&](const QString& name) { const QString f = dir.filePath(name); QDir().mkpath(QFileInfo(f).path()); QFile::copy(pads::path(*p.track(id), 0), f); };
        for (const char* n : { "Kicks/Deep 10.wav", "Kicks/Deep 2.wav", "Snare A.wav", "Closed Hat.wav", "Open Hat.wav", "Kick loop.wav", "Texture.wav" }) put(QString::fromLatin1(n));
        Track kit;
        kit.type = InstrumentType::DrumPads;
        check(ownkits::fromFolder(dir.path(), kit) && pads::name(kit, 0) == "Deep 2" && pads::name(kit, 9) == "Deep 10" && pads::name(kit, 2) == "Snare A" && pads::name(kit, 6) == "Closed Hat"
                  && pads::name(kit, 10) == "Open Hat", "a kit from a folder of drums");
        Track none;
        check(!ownkits::fromFolder(dir.filePath("nothing"), none), "nothing in an empty folder");
        const QString second = dir.filePath("Kicks/Deep 2.wav");
        check(QFileInfo(ownkits::neighbour(second, 1)).fileName() == "Deep 10.wav" && QFileInfo(ownkits::neighbour(second, -1)).fileName() == "Deep 10.wav"
                  && QFileInfo(ownkits::neighbour(dir.filePath("Closed Hat.wav"), 1)).fileName().isEmpty(), "the next sound of the same kind");
        pads::setSounds(kit, 0, { second, dir.filePath("Texture.wav") });
        pads::setPick(kit, 0, PadMore::ByStrength);
        pads::setMuted(kit, 2, true);
        kit.params[size_t(pads::param(0, PadP::Decay))] = 0.5f;
        const QString name = QStringLiteral("Self test kit %1").arg(QCoreApplication::applicationPid());
        QString error;
        const bool saved = ownkits::save(kit, name, &error) && ownkits::list().contains(name);
        dir.remove();       // it holds its own sounds
        Track back;
        back.type = InstrumentType::DrumPads;
        const bool read = ownkits::load(name, back, &error);
        const QStringList two = pads::sounds(back, 0);
        check(saved && read && two.size() == 2 && QFile::exists(two[0]) && QFile::exists(two[1]) && two[0].startsWith(ownkits::folder()) && pads::pick(back, 0) == PadMore::ByStrength
                  && back.params[size_t(pads::param(0, PadP::Decay))] == 0.5f && !pads::muted(back, 2) && pads::name(back, 2) == "Snare A", "a kit is kept with its sounds and its settings");
        QDir(ownkits::folder() + QLatin1Char('/') + name).removeRecursively();
    }

    // Drums in tune: a kick that falls from 200 to 55.8 Hz is heard at the bottom, noise has no note
    {
        double phase = 0;
        const auto kick = sound(0.45, [&](double t) { phase += 2 * M_PI * (55.8 + 145 * std::exp(-t * 30)) / kRate; return 0.8 * std::sin(phase) * std::exp(-t * 6); });
        const double heard = analysis::drumNote(*kick), wanted = 69 + 12 * std::log2(55.8 / 440);
        fprintf(stderr, "     kick heard at %.2f, it is at %.2f\n", heard, wanted);
        unsigned seed = 7;
        const auto hiss = sound(0.3, [&](double t) { seed = seed * 1664525u + 1013904223u; return int(seed) / 2147483648.0 * 0.5 * std::exp(-t * 12); });
        check(std::abs(heard - wanted) < 0.35 && analysis::drumNote(*hiss) < 0, "the note of a kick");
        using drumtuning::away;
        check(std::abs(away(33.4, 9, ScaleType::Minor, true) + 0.4f) < 1e-4f && std::abs(away(35, 9, ScaleType::Minor, true) + 2) < 1e-4f && std::abs(away(48.2, 9, ScaleType::Minor, false) + 0.2f) < 1e-4f
                  && std::abs(away(49, 9, ScaleType::Major, false)) < 1e-4f, "the nearest right note");
        Track kit = *p.track(id);
        const auto first = drumtuning::toKey(kit, 9, ScaleType::Minor);
        for (const auto& d : first) {
            fprintf(stderr, "     %-24s %.2f %+.2f\n", qPrintable(pads::name(kit, d.pad)), d.note, double(d.pitch));
            kit.params[size_t(pads::param(d.pad, PadP::Pitch))] = d.pitch;
        }
        bool still = true;
        for (const auto& d : drumtuning::toKey(kit, 9, ScaleType::Minor)) still &= std::abs(d.pitch - kit.params[size_t(pads::param(d.pad, PadP::Pitch))]) < 0.01f;
        check(!first.empty() && still, "a kit is tuned once");
    }

    // The instrument itself: three pads with a sine each
    auto play = [&](const Track& t, const std::vector<std::pair<int, int>>& hits, double seconds) {   // block, pad
        DrumPadsInstrument inst;
        inst.prepare(kRate);
        for (int i = 0; i < 3; ++i) inst.setSound(i, 0, sound(1.0, [&](double x) { return 0.5 * sine(200.0 * (i + 1), x); }));
        std::vector<float> l, r;
        for (int b = 0; b < int(seconds * kRate / 128); ++b) {
            std::vector<float> bl(128, 0.f), br(128, 0.f);
            std::vector<NoteEvent> ev;
            for (const auto& [at, pad] : hits) if (at == b) { ev.push_back({ 0, true, pads::keyOf(pad), 1.f, false, 1 }); ev.push_back({ 0, false, pads::keyOf(pad), 0.f, false, 1 }); }
            inst.process(bl.data(), br.data(), 128, ev, t);
            l.insert(l.end(), bl.begin(), bl.end());
            r.insert(r.end(), br.begin(), br.end());
        }
        return std::pair(l, std::pair(r, inst.isSilent()));
    };
    Track t = *p.track(id);
    t.params = defaultValues(instrumentParams(InstrumentType::DrumPads));
    const auto whole = play(t, { { 0, 0 } }, 1.2);
    check(loudest(whole.first, 0.8, 0.99) > 0.3f && whole.second.second, "a pad rings to its end, however short the note");
    t.params[size_t(pads::param(0, PadP::Decay))] = 0.1f;
    t.params[size_t(pads::param(0, PadP::Pan))] = -1;
    const auto cut = play(t, { { 0, 0 } }, 1.2);
    check(loudest(cut.first, 0.0, 0.05) > 0.2f && loudest(cut.first, 0.4, 1.0) < 1e-3f && loudest(cut.second.first, 0.0, 1.0) < 1e-3f, "decay and pan of one pad");
    check(loudest(play(t, { { 0, 1 } }, 0.8).second.first, 0.5, 0.7) > 0.3f, "leave the others alone");
    for (const int i : { 1, 2 }) t.params[size_t(pads::param(i, PadP::Choke))] = 2;
    t.params[size_t(pads::param(2, PadP::Level))] = 0;
    check(loudest(play(t, { { 0, 1 }, { 50, 2 } }, 0.8).first, 0.2, 0.7) < 1e-3f, "a pad stops another one of its group");

    // Several sounds on a pad: which one a hit plays is told by its level
    {
        Track more = *p.track(id);
        more.params = defaultValues(instrumentParams(InstrumentType::DrumPads));
        DrumPadsInstrument inst;
        inst.prepare(kRate);
        for (int i = 0; i < 3; ++i) inst.setSound(4, i, sound(0.005, [i](double) { return 0.1 * (1 << i); }));
        const auto hits = [&](int pick, const std::vector<float>& strengths) {      // 1, 2 and 4: the three sounds
            pads::setPick(more, 4, pick);
            inst.allNotesOff();
            std::vector<int> heard;
            for (const float v : strengths) {
                std::vector<float> L(480, 0.f), R(480, 0.f);
                inst.process(L.data(), R.data(), 480, { { 0, true, pads::keyOf(4), v, false, 1 } }, more);
                heard.push_back(int(std::lround(L[50] / (v * dsp::faderGain(more.params[size_t(pads::param(4, PadP::Level))])) / 0.1f)));
            }
            return heard;
        };
        const std::vector<float> even(12, 1.f);
        const auto turns = hits(PadMore::InTurn, even), chance = hits(PadMore::ByChance, even);
        check(std::vector<int>(turns.begin(), turns.begin() + 5) == std::vector<int>({ 1, 2, 4, 1, 2 }), "the sounds of a pad, one after the other");
        bool differ = true;
        for (size_t i = 1; i < chance.size(); ++i) differ &= chance[i] != chance[i - 1];
        check(differ && std::set<int>(chance.begin(), chance.end()).size() == 3 && hits(PadMore::ByChance, even) == chance, "by chance, never the same twice, and the same song each time");
        check(hits(PadMore::ByStrength, { 0.2f, 0.5f, 0.9f, 1.f }) == std::vector<int>({ 1, 2, 4, 4 }), "soft and hard hits");
        check(hits(PadMore::Together, { 1.f }) == std::vector<int> { 7 }, "all together");
        // Mute and solo, among the pads
        pads::setSounds(more, 2, { QStringLiteral("/another.wav") });
        pads::setSounds(more, 4, { QStringLiteral("/one.wav") });
        pads::setSounds(more, 9, {});
        pads::setMuted(more, 4, true);
        const bool muted = hits(PadMore::Together, { 1.f }) == std::vector<int> { 0 };
        pads::setMuted(more, 4, false);
        pads::setSolo(more, 2, true, false);
        const bool other = hits(PadMore::Together, { 1.f }) == std::vector<int> { 0 };
        pads::setSolo(more, 4, true, false);
        const bool both = hits(PadMore::Together, { 1.f }) == std::vector<int> { 7 } && !pads::silent(more, 2);
        pads::setSolo(more, 4, true, true);
        check(muted && other && both && pads::silent(more, 2), "a pad is muted, or in solo, among the others");
        pads::setSolo(more, 4, false, true);
        pads::setSolo(more, 9, true, false);
        check(!pads::silent(more, 2), "an empty pad in solo silences nobody");
    }

    // Two pads change places: what was written sounds the same
    const int clip = p.addNoteClip(id, 0, TICKS_PER_BAR).id;
    Note a, b;
    a.key = pads::keyOf(0);
    b.key = pads::keyOf(6);
    p.pattern(p.clip(clip)->patternId)->notes = { a, b };
    const QString kick = pads::path(*p.track(id), 0);
    pads::setSounds(*p.track(id), 0, { kick, QStringLiteral("/kick 2.wav"), QStringLiteral("/kick 3.wav") });
    pads::setPick(*p.track(id), 0, PadMore::ByStrength);
    pads::setMuted(*p.track(id), 0, true);
    const auto setting = [&](int pad) { return QStringLiteral("tr/%1/p/%2").arg(id).arg(pads::param(pad, PadP::Pitch)); };
    modulation::addLfo(p, setting(0));
    modulation::link(p, 0, setting(6));
    pads::swap(p, id, 0, 6);
    check(p.lfos.size() == 1 && p.lfos[0].param == setting(6) && p.macros[0].targets.size() == 1 && p.macros[0].targets[0].param == setting(0), "LFOs and macros follow the pad that they move");
    const auto& notes = p.pattern(p.clip(clip)->patternId)->notes;
    check(pads::path(*p.track(id), 6) == kick && notes[0].key == pads::keyOf(6) && notes[1].key == pads::keyOf(0) && p.track(id)->params[size_t(pads::param(0, PadP::Choke))] == 1.f, "pads change places, notes and settings follow");

    Project q;
    check(q.fromJson(p.toJson()) && q.track(id)->padSamples == p.track(id)->padSamples && q.track(id)->params == p.track(id)->params, "pads are saved");
    check(q.referencedFiles().contains(kick) && q.referencedFiles().contains(QStringLiteral("/kick 3.wav")), "their sounds are files of the project");
    check(pads::sounds(*q.track(id), 6).size() == 3 && pads::pick(*q.track(id), 6) == PadMore::ByStrength && pads::muted(*q.track(id), 6) && !pads::muted(*q.track(id), 0) && pads::sounds(*q.track(id), 0).size() == 1, "a pad moves and is saved with all its sounds");
    // Two people change two pads at the same time
    Project mine = {}, yours = {};
    mine.fromJson(p.toJson());
    yours.fromJson(p.toJson());
    pads::setSound(*mine.track(id), 1, QStringLiteral("/mine.wav"));
    pads::setSound(*yours.track(id), 2, QStringLiteral("/yours.wav"));
    const auto base = doc::flatten(p.toJson());
    auto merged = doc::flatten(mine.toJson());
    doc::apply(merged, doc::diff(base, doc::flatten(yours.toJson())));
    check(q.fromJson(doc::build(merged, mine.toJson())) && pads::path(*q.track(id), 1) == QStringLiteral("/mine.wav") && pads::path(*q.track(id), 2) == QStringLiteral("/yours.wav"), "and merged one by one in a session");

    // A groove fills the pads of the selected track
    auto& app = App::get();
    app.newProject(QStringLiteral("halfstar.basic"));
    size_t before;
    int drums;
    {
        auto g = app.project().lock();
        Track& d = app.project().addTrack(TrackKind::Instrument, InstrumentType::DrumPads, QStringLiteral("Pads"));
        drums = d.id;
        pads::loadKit(d, kits.front().plugin);
        before = app.project().tracks.size();
    }
    app.selectTrack(drums);
    if (!Extensions::get().grooves.isEmpty()) {
        arranging::applyGroove(Extensions::get().grooves.front(), {});
        auto g = app.project().lock();
        const Clip* c = app.project().noteClipAt(drums, app.project().loopStart);
        const Pattern* pat = c ? app.project().pattern(c->patternId) : nullptr;
        std::set<int> keys;
        if (pat) for (const Note& n : pat->notes) keys.insert(n.key);
        check(app.project().tracks.size() == before && keys.count(pads::keyOf(0)) && keys.count(pads::keyOf(6)) && keys.size() >= 3, "a groove plays the pads");
    }
}

// Every kind of file that the Browser shows can be read, to its end
void fileFormats() {
    QString recording;
    if (const auto* d = PluginManager::instance().find(QStringLiteral("HalfstarAcoustic"))) {
        QDirIterator it(d->dir, { QStringLiteral("036.ogg") }, QDir::Files, QDirIterator::Subdirectories);
        if (it.hasNext()) recording = it.next();
    }
    QFile f(recording);
    if (f.open(QIODevice::ReadOnly)) {
        // The last page of an OGG file says how many frames there are
        const QByteArray all = f.readAll();
        const qsizetype page = all.lastIndexOf("OggS");
        qint64 frames = 0;
        std::memcpy(&frames, all.constData() + page + 6, 8);
        qint32 rate = 0;
        std::memcpy(&rate, all.constData() + all.indexOf("vorbis") + 6 + 5, 4);
        const SamplePtr s = SampleCache::decodeFile(recording, float(rate));
        check(s && std::abs(s->frames() - frames) <= 2048 && s->frames() > rate / 2, "OGG files are read to their end");
    }
    QTemporaryDir dir;
    QFile aiff(dir.filePath(QStringLiteral("tone.aif")));
    if (aiff.open(QIODevice::WriteOnly)) {
        const auto be = [&](quint32 v, int bytes) { for (int i = bytes - 1; i >= 0; --i) aiff.putChar(char(v >> (8 * i))); };
        constexpr int N = 24000;
        aiff.write("FORM"); be(4 + 26 + 16 + N * 2, 4); aiff.write("AIFF");
        aiff.write("COMM"); be(18, 4); be(1, 2); be(N, 4); be(16, 2);
        aiff.write(QByteArray::fromHex("400ebb80000000000000"));     // 48000, in 80 bits
        aiff.write("SSND"); be(8 + N * 2, 4); be(0, 4); be(0, 4);
        for (int i = 0; i < N; ++i) be(quint16(qint16(std::lround(16000 * sine(440, i / double(kRate))))), 2);
        aiff.close();
        const SamplePtr s = SampleCache::decodeFile(aiff.fileName(), kRate);
        check(s && s->frames() == 24000 && std::abs(s->left[27] - 0.488f) < 0.01f, "AIFF files are read");
    }
}

// A drummer who is late and early goes back to the grid, and nothing else changes
void timing() {
    // 120 BPM: a beat is half a second. Eight hits, each with its own mistake, in milliseconds
    const double late[] = { 30, -25, 40, 12, -38, 22, -15, 35 };
    std::vector<double> played;
    for (int i = 0; i < 8; ++i) played.push_back(0.5 + i * 0.5 + late[i] / 1000);
    const auto drums = sound(6, [&](double t) {
        double v = 0;
        for (const double at : played) if (t >= at) v += 0.7 * std::sin(2 * M_PI * 180 * (t - at) + 1) * std::exp(-(t - at) * 18);
        return v;
    });
    const auto found = warp::onsets(*drums);
    double worst = found.size() == played.size() ? 0 : 1;
    for (size_t i = 0; i < std::min(found.size(), played.size()); ++i) worst = std::max(worst, std::abs(found[i] - played[i]));
    fprintf(stderr, "     %d hits, %.2f ms away at most\n", int(found.size()), worst * 1000);
    check(worst < 0.002, "hits are heard at their place");
    // Words that swell, over a hum
    const auto voice = sound(4, [&](double t) { const double in = std::fmod(t, 1.0); return 0.01 * sine(100, t) + (in > 0.3 && in < 0.8 ? 0.4 * std::min(1.0, (in - 0.3) / 0.03) * std::min(1.0, (0.8 - in) / 0.1) * chord({ 57, 64 }, t) * 5 : 0); });
    const auto words = warp::onsets(*voice);
    fprintf(stderr, "     words at"); for (const double w : words) fprintf(stderr, " %.3f", w); fprintf(stderr, "\n");
    check(words.size() == 4 && std::abs(words[1] - 1.3) < 0.02, "words are heard one by one");
    check(warp::onsets(*sound(3, [](double t) { return 0.5 * sine(55, t) * std::min(1.0, t * 100); })).size() <= 1, "a held bass note is one hit");

    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("late drums.wav"));
    SampleCache::writeWav(path, drums->left.data(), drums->right.data(), drums->frames(), int(kRate), 32);
    auto& app = App::get();
    app.newProject(QStringLiteral("halfstar.basic"));
    Clip c;
    {
        auto g = app.project().lock();
        Project& p = app.project();
        p.clear(); p.tracks.clear(); p.clips.clear(); p.patterns.clear(); p.master.effects.clear();
        p.bpm = 120;
        p.looping = false;
        const int track = p.addTrack(TrackKind::Audio, InstrumentType::Sampler, QStringLiteral("Drums")).id;
        c.id = p.newId();
        c.type = ClipType::Audio;
        c.track = track;
        c.length = 12 * PPQ;
        c.audioPath = path;
        c.tempoSync = true;
        c.sourceBpm = 120;
        warp::tighten(c, found, PPQ, 1, 120);
        p.clips.push_back(c);
        ++p.structureVersion;
    }
    app.notifyChanged(true);
    const auto away = [&](double beat, double from, double part) {     // how far the hits of the engine are from `part` of their mistakes
        app.engine().prepareOffline(kRate);
        app.engine().setPosition(from * PPQ);
        app.engine().play();
        std::vector<float> all, buffer(960);
        while (all.size() < size_t(6 * kRate)) { app.engine().audioCallback(buffer.data(), 480); for (int i = 0; i < 480; ++i) all.push_back(buffer[size_t(i) * 2]); }
        app.engine().stop();
        Sample out;
        out.sampleRate = kRate;
        out.left = out.right = all;
        const auto heard = warp::onsets(out);
        double most = 0;
        for (int i = 0; i < 8; ++i) {
            const double at = (1 + i - from) * beat + part * late[i] / 1000;
            if (at < 0.05) continue;
            double nearest = 1;
            for (const double h : heard) nearest = std::min(nearest, std::abs(h - at));
            most = std::max(most, nearest);
        }
        fprintf(stderr, "     %.1f ms away at most, %d hits\n", most * 1000, int(heard.size()));
        return most;
    };
    check(away(0.5, 0, 0) < 0.006, "tightened hits are played on the beats");
    { auto g = app.project().lock(); warp::tighten(app.project().clips[0], found, PPQ, 0.5, 120); ++app.project().structureVersion; }
    app.notifyChanged(true);
    check(away(0.5, 0, 0.5) < 0.006, "half way to the grid");
    { auto g = app.project().lock(); warp::tighten(app.project().clips[0], found, PPQ, 1, 120); app.project().bpm = 90; ++app.project().structureVersion; }
    app.notifyChanged(true);
    check(away(60.0 / 90, 0, 0) < 0.008, "still on the beats at another tempo");
    // Cut in two: the second part goes on as before
    { auto g = app.project().lock(); app.project().bpm = 120; Clip& x = app.project().clips[0]; x.offset += 4 * PPQ; x.start += 4 * PPQ; x.length -= 4 * PPQ; ++app.project().structureVersion; }
    app.notifyChanged(true);
    check(away(0.5, 4.5, 0) < 0.006, "a clip that is cut stays in time");
}

bool wait(const std::function<bool()>& done, int seconds) {
    QElapsedTimer clock;
    clock.start();
    while (!done() && clock.elapsed() < seconds * 1000) { QThread::msleep(2); QCoreApplication::processEvents(QEventLoop::AllEvents, 20); }
    return done();
}

// Loops brought to another tempo or another key: every hit stays on its beat
void stretching() {
    QTemporaryDir dir;
    std::vector<float> hits(size_t(kRate * 2), 0.f);
    for (int b = 0; b < 8; ++b) for (int i = 0; i < 4000; ++i) hits[size_t(b * kRate / 4 + i)] = float(0.9 * std::exp(-i / 600.0) * sine(1500, i / double(kRate)));
    const QString file = dir.filePath("Hits 120 BPM.wav"), tiny = dir.filePath("Tiny.wav");
    SampleCache::writeWav(file, hits.data(), hits.data(), int(hits.size()), kRate);
    SampleCache::writeWav(tiny, hits.data(), hits.data(), 3000, kRate);
    bool ok = true;
    for (const auto& [ratio, semitones] : { std::pair(0.8, 0.f), std::pair(1.25, 0.f), std::pair(1.0, 3.f), std::pair(1.04, -4.f), std::pair(0.6, 5.f) }) {
        const auto s = SampleCache::instance().stretched(file, ratio, semitones);
        ok &= s->frames() == int(std::round(hits.size() * ratio));
        double level = 0, sum = 0;
        for (int b = 0; b < 8; ++b) {
            // where the sound of this beat is loudest
            const double beat = kRate / 4.0 * ratio;
            const int from = std::max(0, int((b - 0.3) * beat)), to = std::min(s->frames(), int((b + 0.6) * beat));
            int top = from;
            for (int i = from; i < to; ++i) if (std::abs(s->left[size_t(i)]) > std::abs(s->left[size_t(top)])) top = i;
            const double late = (top - b * beat) / kRate;
            if (late < -0.012 || late > 0.012) { fprintf(stderr, "  x%.2f %+.0f: beat %d is %.0f ms away\n", ratio, semitones, b, late * 1000); ok = false; }
            level = b ? level : std::abs(s->left[size_t(top)]);
            sum += b ? std::abs(s->left[size_t(top)]) / 7 : 0;
        }
        if (level < sum * 0.5) { fprintf(stderr, "  x%.2f %+.0f: the first hit is weak, %.2f of %.2f\n", ratio, semitones, level, sum); ok = false; }
    }
    check(ok, "loops keep their beats at another tempo and in another key");
    const auto t = SampleCache::instance().stretched(tiny, 1.2, 0);
    check(t && t->frames() == 3600 && loudest(t->left, 0, 0.03) > 0.3f, "very short sounds too");
}

// The Browser: what is known of the sounds, and listening in time with the song
void finding() {
    using analysis::keyInName;
    const auto is = [](const QString& name, int root, ScaleType scale) { const auto k = keyInName(name); return k.root == root && k.scale == scale; };
    check(is("Melody 90 BPM F#m.wav", 6, ScaleType::Minor) && is("Bbmaj piano.wav", 10, ScaleType::Major) && is("Pad_Am_120.wav", 9, ScaleType::Minor) && is("Keys C# loop.wav", 1, ScaleType::Major)
          && is("808 (C).wav", 0, ScaleType::None) && is("Stab (Cm).wav", 0, ScaleType::Minor), "keys written in names");
    check(keyInName("Kick A.wav").root < 0 && keyInName("Big Drum.wav").root < 0 && keyInName("Dminimal.wav").root < 0, "but not any letter");
    check(analysis::fits({ 0, ScaleType::Major }, 9, ScaleType::Minor) && !analysis::fits({ 0, ScaleType::Minor }, 9, ScaleType::Minor) && analysis::fits({ 4, ScaleType::None }, 9, ScaleType::Minor)
          && !analysis::fits({ 6, ScaleType::None }, 9, ScaleType::Minor), "what fits the key of the project");

    // The sounds that come with the app
    QStringList all;
    for (const auto* lib : PluginManager::instance().providers(QStringLiteral("sounds"))) {
        QDirIterator it(lib->contentDir(QStringLiteral("Sounds")), { "*.wav" }, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) all << QFileInfo(it.next()).absoluteFilePath();
    }
    auto& index = SoundIndex::get();
    index.want(all);
    wait([&] { return !index.pending() && index.info(all.value(all.size() - 1)); }, 90);
    int wrongLoops = 0, drumKeys = 0, alike = 0, hats = 0;
    for (const QString& f : all) {
        const auto i = index.info(f);
        if (!i) { check(false, "every sound is listened to"); return; }
        const QString name = QFileInfo(f).completeBaseName();
        const bool loop = name.contains("BPM") || name.contains("loop", Qt::CaseInsensitive);
        wrongLoops += i->loop != loop;
        drumKeys += i->loop && i->key.valid() && (name.contains("Drum") || name.contains("Break") || name.contains("Percussion"));
        if (name != QStringLiteral("Closed Hat")) continue;
        ++hats;
        const QStringList same = index.similar(f, all, 5);
        int ok = 0;
        for (const QString& s : same) ok += s.contains("Hat");
        alike += ok >= 4;
    }
    check(wrongLoops <= all.size() / 50, "loops and single sounds are told apart");
    check(drumKeys == 0, "a drum loop has no key");
    check(hats > 5 && alike >= hats * 8 / 10, "sounds like a hi-hat: hi-hats");

    // A loop, at the tempo of the project, falls on the beats of the song that plays
    auto& app = App::get();
    auto& engine = app.engine();
    app.newProject(QStringLiteral("halfstar.basic"));
    { auto g = app.project().lock(); app.project().clips.clear(); app.project().bpm = 125; app.project().looping = false; ++app.project().structureVersion; }
    app.notifyChanged(true);
    QTemporaryDir dir;
    std::vector<float> clicks(size_t(kRate * 2), 0.f);           // one bar at 120, a hit on each beat
    for (int b = 0; b < 4; ++b) for (int i = 0; i < 4000; ++i) clicks[size_t(b * kRate / 2 + i)] = float(0.9 * std::exp(-i / 800.0) * sine(1500, i / double(kRate)));
    const QString file = dir.filePath("Clicks 120 BPM.wav");
    SampleCache::writeWav(file, clicks.data(), clicks.data(), int(clicks.size()), kRate);
    engine.play();
    engine.setPosition(TICKS_PER_BAR / 3);
    engine.previewSample(file, 120.0 / 125.0, 0, true);
    wait([&] { return engine.isPreviewing(); }, 10);
    std::vector<float> out(512);
    double worst = 0;
    int heard = 0;
    int quiet = 1 << 20;     // samples since the last loud one
    const double ticksPerFrame = 125.0 * PPQ / (60.0 * engine.sampleRate());
    for (int b = 0; b < int(engine.sampleRate() * 3 / 256); ++b) {
        const double at = engine.positionTicks();
        engine.audioCallback(out.data(), 256);
        for (int i = 0; i < 256; ++i) {
            const float v = std::abs(out[size_t(i * 2)]);
            if (v > 0.15f && quiet > 4800) {
                const double tick = std::fmod(at + i * ticksPerFrame, double(PPQ)), off = std::min(tick, PPQ - tick) / ticksPerFrame / engine.sampleRate();
                worst = std::max(worst, off);
                ++heard;
            }
            quiet = v > 0.15f ? 0 : quiet + 1;
        }
    }
    check(heard >= 3 && heard <= 5 && worst < 0.012, "a loop of the Browser plays in time with the song");
    if (worst >= 0.012 || heard < 3) fprintf(stderr, "  %d hits, %.1f ms away\n", heard, worst * 1000);
    check(!engine.isPreviewing(), "once");
    engine.stop();
}

} // namespace

int runSamplingSelfTest() {
    failures = 0;
    fileFormats();
    timing();
    hearing();
    sampler();
    editing();
    project();
    transcription();
    drumPads();
    failures += runSoundBankSelfTest();
    failures += runSplitSelfTest();
    failures += runBrowserSelfTest();
    stretching();
    finding();
    fprintf(stderr, failures ? "SELFTEST FAILED\n" : "SELFTEST OK\n");
    return failures;
}

} // namespace halfstar
