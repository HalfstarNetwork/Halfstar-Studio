// The Change the Key plugin: which notes move, where they go, and what follows
#include "SongSelfTest.h"
#include "KeyBoard.h"
#include "audio/Sample.h"
#include "core/App.h"
#include "core/Arranging.h"
#include "core/Chains.h"
#include "core/Pads.h"

#include <QTemporaryDir>
#include <cmath>
#include <cstdio>

namespace halfstar {

int runKeyChangeSelfTest() {
    using namespace keychange;
    int failures = 0;
    const auto check = [&](bool ok, const char* what) { fprintf(stderr, "%s %s\n", ok ? "PASS" : "FAIL", what); failures += !ok; };
    constexpr int BAR = TICKS_PER_BAR;

    check(moved(60, 3, 0, ScaleType::Minor, ScaleType::Minor) == 63 && moved(126, 5, 0, ScaleType::None, ScaleType::None) == 119 && moved(2, -5, 0, ScaleType::None, ScaleType::None) == 9, "higher, lower, and never off the keyboard");
    check(moved(63, 0, 0, ScaleType::Minor, ScaleType::Major) == 64 && moved(70, 0, 0, ScaleType::Minor, ScaleType::Major) == 71 && moved(67, 0, 0, ScaleType::Minor, ScaleType::Major) == 67 && moved(64, 0, 0, ScaleType::Major, ScaleType::Minor) == 63, "from minor to major and back");
    {
        bool fits = true, rises = true;
        for (int from = 1; from < int(ScaleType::Count); ++from) for (int to = 1; to < int(ScaleType::Count); ++to) for (int root = 0; root < 12; ++root) for (int by = -12; by <= 12; ++by) {
            if (!canBecome(ScaleType(from), ScaleType(to))) continue;
            int before = -1;
            for (int key = 30; key < 90; ++key) {
                if (!noteInScale(key, root, ScaleType(from))) continue;
                const int k = moved(key, by, root, ScaleType(from), ScaleType(to));
                fits &= noteInScale(k, root + by, ScaleType(to));
                rises &= k > before;
                before = k;
            }
        }
        check(fits && rises, "a melody in one key is in the other, and keeps its shape, for every key and scale");
        check(!canBecome(ScaleType::Minor, ScaleType::MinorPentatonic) && !canBecome(ScaleType::None, ScaleType::Major), "scales that do not have as many notes are not offered");
    }

    auto& a = App::get();
    Project& p = a.project();
    a.newProject(QStringLiteral("halfstar.basic"));
    QTemporaryDir dir;
    a.engine().setRecordingsDir(dir.path());
    const QString guitar = dir.filePath(QStringLiteral("Guitar.wav")), beat = dir.filePath(QStringLiteral("Beat.wav"));
    {
        std::vector<float> chord(48000 * 4), hits(48000 * 4);
        unsigned seed = 1;
        for (size_t i = 0; i < chord.size(); ++i) {
            const int bar = int(i / 48000);
            static const int keys[4][3] = { { 57, 60, 64 }, { 53, 57, 60 }, { 60, 64, 67 }, { 55, 59, 62 } };
            for (const int k : keys[bar]) for (int h = 1; h < 5; ++h) chord[i] += 0.08f / float(h) * float(std::sin(6.283185307 * std::fmod(440 * std::pow(2.0, (k - 69) / 12.0) * h * double(i) / 48000, 1.0)));
            seed = seed * 1664525u + 1013904223u;
            hits[i] = (float(seed >> 8) / 8388608.f - 1) * 0.6f * std::exp(-float(i % 12000) / 700);
        }
        SampleCache::writeWav(guitar, chord.data(), chord.data(), int(chord.size()), 48000, 24, nullptr);
        SampleCache::writeWav(beat, hits.data(), hits.data(), int(hits.size()), 48000, 24, nullptr);
    }
    int keys, kick, twin, strings;
    {
        auto g = p.lock();
        p.clear();
        p.scaleRoot = 9;
        p.scale = ScaleType::Minor;
        p.bpm = 120;
        p.loopStart = 4 * BAR;
        p.loopEnd = 8 * BAR;
        keys = p.addTrack(TrackKind::Instrument, InstrumentType::Synth, QStringLiteral("Keys")).id;
        Note low, high;
        low.key = 57; high.key = 60; high.start = PPQ;
        p.pattern(p.addNoteClip(keys, 0, 4 * BAR, BAR).patternId)->notes = { low, high };
        const int first = p.clips.back().id;
        p.duplicateClip(first, 4 * BAR);
        p.duplicateClip(first, 8 * BAR).transpose = 7;
        kick = p.addTrack(TrackKind::Instrument, InstrumentType::Sampler, QStringLiteral("Kick")).id;
        p.duplicateClip(first, 0).track = kick;         // the same notes, on drums
        twin = p.addTrack(TrackKind::Audio, InstrumentType::Sampler, QStringLiteral("Beat")).id;
        strings = p.addTrack(TrackKind::Audio, InstrumentType::Sampler, QStringLiteral("Guitar")).id;
        for (const auto& [track, file] : { std::pair(twin, beat), { strings, guitar } }) {
            Clip c;
            c.id = p.newId(); c.type = ClipType::Audio; c.track = track; c.start = 2 * BAR; c.length = 4 * BAR; c.audioPath = file; c.tempoSync = false;
            p.clips.push_back(c);
        }
        EffectSlot e;
        e.uid = p.newId();
        e.type = effectForFeature(QStringLiteral("effect:Resonator"));
        e.params = defaultValues(effectParams(e.type));
        chains::tuneToProject(e, p);
        p.track(keys)->effects.push_back(e);
    }
    a.notifyChanged(true);
    a.selectTrack(keys);
    a.commit(QStringLiteral("test"));
    const auto heard = [&](int track) { std::vector<int> out; for (const Note& n : arranging::songNotes(p, track)) if (n.start % BAR < 2 * PPQ) out.push_back(n.key); return out; };
    const auto pitch = [&](int track) { std::vector<float> out; for (const Clip& c : p.clips) if (c.track == track) out.push_back(c.pitch); return out; };
    const auto keyOf = [&] { const EffectSlot& e = p.track(keys)->effects[0]; const auto& infos = effectParams(e.type); QString t; for (size_t i = 0; i < infos.size(); ++i) if (infos[i].name == "Key" || infos[i].name == "Scale") t += infos[i].format(e.params[i]) + QLatin1Char(' '); return t; };
    const auto before = heard(keys), drums = heard(kick);
    const QJsonObject was = p.toJson();
    const int steps = int(a.history().size());
    KeyBoard b;
    b.start();
    QString chosen;
    for (const auto& t : b.tracks()) if (t.toMap()["on"].toBool()) chosen += t.toMap()["name"].toString() + QLatin1Char(' ');
    check(chosen == "Keys Guitar " && b.from() == "A minor" && b.recordings(), "what has notes moves, drums and drum loops do not");
    b.setBy(-3);
    check(b.to() == "F# minor", "the new key is told");
    b.apply();
    {
        const auto now = heard(keys);
        bool lower = now.size() == before.size();
        for (size_t i = 0; lower && i < now.size(); ++i) lower &= now[i] == before[i] - 3;
        check(lower && heard(kick) == drums, "every note three semitones lower, but the drums that shared them");
        check(pitch(strings) == std::vector<float> { -3 } && pitch(twin) == std::vector<float> { 0 }, "recordings too, but the beat");
        check(p.scaleRoot == 6 && p.scale == ScaleType::Minor && keyOf().startsWith("F#"), "the song and its effects have the new key");
        check(int(a.history().size()) == steps + 1 && p.linkedCount(p.clips[0].patternId) == 3, "one step of the history, linked clips stay linked");
    }
    a.undo();
    { QJsonObject now = p.toJson(); now[QStringLiteral("nextId")] = was[QStringLiteral("nextId")]; check(now == was, "undo"); }
    b.start();
    b.setScale(int(b.scales().indexOf(scaleName(ScaleType::Major))));
    check(b.to() == "A major", "from minor to major");
    b.apply();
    {
        const auto now = heard(keys);
        bool major = !now.empty();
        for (const int k : now) major &= noteInScale(k, 9, ScaleType::Major);
        check(major && now[0] == 57 && now[1] == 61 && p.scale == ScaleType::Major && keyOf().contains("Major"), "notes, transposed clips and effects are in the major scale");
        check(pitch(strings) == std::vector<float> { 0 }, "a recording does not change its scale");
    }
    a.undo();
    b.start();
    b.setSection(true);
    b.setBy(2);
    check(b.to() == "B minor", "only some bars");
    b.apply();
    {
        const auto now = heard(keys);
        bool right = now.size() == before.size();
        for (size_t i = 0; right && i < now.size(); ++i) right &= now[i] == before[i] + (i >= 8 && i < 16 ? 2 : 0);
        check(right && p.scaleRoot == 9 && heard(kick) == drums, "the bars of the section are a tone higher, the others and the key stay");
        check(pitch(strings).size() == 2 && pitch(strings)[0] + pitch(strings)[1] == 2, "a recording is cut where the section begins");
    }
    a.undo();
    b.start();
    for (const auto& t : b.tracks()) if (t.toMap()["on"].toBool()) b.toggleTrack(t.toMap()["id"].toInt());
    b.setBy(5);
    const int now = a.historyIndex();
    b.apply();
    check(a.historyIndex() == now && heard(keys) == before, "no track, no change");
    { auto g = p.lock(); p.clear(); }
    a.notifyChanged(true);
    a.engine().setRecordingsDir({});
    return failures;
}

} // namespace halfstar
