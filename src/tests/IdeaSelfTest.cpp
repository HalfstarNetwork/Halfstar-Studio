// The Ideas plugin: what is kept of a song, and what it becomes in another one
#include "SongSelfTest.h"
#include "IdeaBoard.h"
#include "audio/Sample.h"
#include "core/App.h"
#include "core/Arranging.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <cstdio>

namespace halfstar {

int runIdeaSelfTest() {
    int failures = 0;
    const auto check = [&](bool ok, const char* what) { fprintf(stderr, "%s %s\n", ok ? "PASS" : "FAIL", what); failures += !ok; };
    constexpr int BAR = TICKS_PER_BAR;
    const QString name = QStringLiteral("Selftest idea");
    const auto clean = [&] { QDir(ideas::folder() + QLatin1Char('/') + name).removeRecursively(); };
    clean();
    QTemporaryDir dir;
    const QString beat = dir.filePath(QStringLiteral("Beat.wav"));
    { std::vector<float> w(48000, 0.2f); SampleCache::writeWav(beat, w.data(), w.data(), int(w.size()), 48000, 24, nullptr); }

    auto& a = App::get();
    Project& p = a.project();
    a.newProject(QStringLiteral("halfstar.basic"));
    int lead, layer, room, other, kick;
    {
        auto g = p.lock();
        p.clear();
        p.bpm = 90;
        p.addTempo({ 4 * BAR, 100, false });
        p.scaleRoot = 9;
        p.scale = ScaleType::Minor;
        other = p.addTrack(TrackKind::Instrument, InstrumentType::Synth, QStringLiteral("Other")).id;
        lead = p.addTrack(TrackKind::Instrument, InstrumentType::Synth, QStringLiteral("Lead")).id;
        layer = p.addTrack(TrackKind::Instrument, InstrumentType::Synth, QStringLiteral("Layer")).id;
        kick = p.addTrack(TrackKind::Instrument, InstrumentType::Sampler, QStringLiteral("Kick")).id;
        const int sound = p.addTrack(TrackKind::Audio, InstrumentType::Sampler, QStringLiteral("Beat")).id;
        room = p.addTrack(TrackKind::Bus, InstrumentType::Sampler, QStringLiteral("Room")).id;
        p.track(layer)->notesFrom = lead;
        p.track(lead)->sends = { { room, 0.3f } };
        p.track(lead)->automation << QStringLiteral("tr/%1/vol").arg(lead) << QStringLiteral("tr/%1/send/%2").arg(lead).arg(room);
        Note low, high;
        low.key = 57; high.key = 60; high.start = BAR;
        p.pattern(p.addNoteClip(lead, 0, 8 * BAR, 2 * BAR).patternId)->notes = { low, high };
        p.pattern(p.addNoteClip(kick, 0, 8 * BAR, BAR).patternId)->notes = { Note {} };
        p.addNoteClip(other, 0, 4 * BAR);
        Clip c;
        c.id = p.newId(); c.type = ClipType::Audio; c.track = sound; c.start = 4 * BAR; c.length = BAR; c.audioPath = beat; c.sourceBpm = 100;
        p.clips.push_back(c);
        for (const QString& param : p.track(lead)->automation) {
            Clip m;
            m.id = p.newId(); m.type = ClipType::Automation; m.track = lead; m.start = 0; m.length = 8 * BAR; m.paramId = param; m.points = { { 0, 0.f }, { 8 * BAR, 1.f } };
            p.clips.push_back(m);
        }
        p.loopStart = 4 * BAR;
        p.loopEnd = 6 * BAR;
    }
    a.notifyChanged(true);
    a.commit(QStringLiteral("test"));
    const QJsonObject was = p.toJson();
    const auto keysOf = [](const Project& s, int track) { std::vector<std::pair<int, int>> out; for (const Note& n : arranging::songNotes(s, track)) out.push_back({ n.start, n.key }); return out; };
    using Keys = std::vector<std::pair<int, int>>;
    {
        Project out;
        check(ideas::only(p, out) && out.tracks.size() == 5 && !out.track(other) && out.track(layer) && out.track(room) && out.bpm == 100 && out.tempos.empty(), "the tracks that play there, their layers and their buses, at the tempo of these bars");
        check(keysOf(out, lead) == Keys({ { 0, 57 }, { BAR, 60 } }) && out.loopStart == 0 && out.loopEnd == 2 * BAR, "their bars only, from the first one");
        bool half = false;
        for (const Clip& c : out.clips) if (c.type == ClipType::Automation) half = c.start == 0 && c.length == 2 * BAR;
        check(half && p.toJson() == was, "with their automation, and the song does not change");
        Project nothing;
        { auto g = p.lock(); p.loopStart = 40 * BAR; p.loopEnd = 41 * BAR; }
        QString error;
        check(!ideas::only(p, nothing) && !ideas::save(p, name, &error) && !error.isEmpty() && !ideas::exists(name), "bars where nothing plays are refused");
        { auto g = p.lock(); p.loopStart = 4 * BAR; p.loopEnd = 6 * BAR; }
    }
    {
        IdeaBoard b;
        b.start();
        check(b.keep(QStringLiteral(" ") + name) && ideas::exists(name) && QFile::exists(ideas::listenPath(name)), "kept, with a recording to listen to");
        const auto first = b.list().value(0).toMap();
        check(first["name"] == name && first["about"].toString().startsWith("2 bars") && first["about"].toString().contains("100 BPM") && first["about"].toString().contains("A minor") && first["listen"].toBool(), "the latest is on top, with what it is");
        const SamplePtr s = SampleCache::instance().get(ideas::listenPath(name));
        check(s && std::abs(s->seconds() - 4.8) < 0.05, "the recording is as long as the bars");
    }
    QFile::remove(beat);

    // In a song that has begun, in another key
    a.newProject(QStringLiteral("halfstar.basic"));
    {
        auto g = p.lock();
        p.clear();
        p.bpm = 140;
        p.scaleRoot = 11;
        p.scale = ScaleType::Minor;
        const int mine = p.addTrack(TrackKind::Instrument, InstrumentType::Synth, QStringLiteral("Lead")).id;
        p.addNoteClip(mine, 0, BAR);
        room = p.addTrack(TrackKind::Bus, InstrumentType::Sampler, QStringLiteral("Room")).id;
        p.loopStart = 8 * BAR;
        p.loopEnd = 12 * BAR;
    }
    a.notifyChanged(true);
    a.commit(QStringLiteral("test"));
    const auto named = [&](const char* n) { for (const Track& t : p.tracks) if (t.name == QLatin1String(n)) return t.id; return 0; };
    const int steps = int(a.history().size());
    IdeaBoard b;
    b.start();
    check(b.add(name) && int(a.history().size()) == steps + 1, "added to another song, one step of the history");
    {
        const int now = named("Lead 2");
        check(now && p.tracks.size() == 6 && p.bpm == 140 && p.scaleRoot == 11, "on tracks of its own; the song keeps its tempo and its key");
        check(keysOf(p, now) == Keys({ { 8 * BAR, 59 }, { 9 * BAR, 62 } }), "where the loop section begins, in the key of the song");
        check(keysOf(p, named("Kick")) == Keys({ { 8 * BAR, 60 }, { 9 * BAR, 60 } }), "drums as they were");
        const Track* t = p.track(now);
        check(t->sends.size() == 1 && t->sends[0].target == room && p.track(named("Layer"))->notesFrom == now, "layers and buses find each other");
        int curves = 0;
        for (const Clip& c : p.clips) if (c.type == ClipType::Automation) curves += c.track == now && resolveParam(p, c.paramId).valid();
        check(curves == 2 && t->automation.size() == 2 && t->automation[1] == QStringLiteral("tr/%1/send/%2").arg(now).arg(room), "its automation moves its own knobs");
        bool sounds = false;
        for (const Clip& c : p.clips) if (c.type == ClipType::Audio) sounds = QFile::exists(c.audioPath) && c.pitch == 0;
        check(sounds, "its sounds were kept with it");
    }
    a.undo();
    check(p.tracks.size() == 2, "undo");
    b.setProperty("inKey", false);
    check(b.add(name) && keysOf(p, named("Lead 2"))[0].second == 57, "or in its own key");
    // In an empty song
    a.newProject(QStringLiteral("halfstar.basic"));
    { auto g = p.lock(); p.clear(); p.loopStart = 4 * BAR; p.loopEnd = 5 * BAR; }
    check(b.add(name) && p.bpm == 100 && p.scaleRoot == 9 && p.scale == ScaleType::Minor && keysOf(p, named("Lead"))[0] == std::pair(0, 57), "an empty song begins with it: its tempo, its key, from the first bar");
    check(!b.add(QStringLiteral("Selftest that does not exist")) && !b.problem().isEmpty(), "an idea that is gone says so");
    { auto g = p.lock(); p.clear(); }
    a.notifyChanged(true);
    a.engine().stopPreview();
    clean();
    return failures;
}

} // namespace halfstar
