// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Audio to Notes — writes what was sung, played or beatboxed in an audio clip as notes, on new
// tracks. Found in the Sound menu of audio clips.
#include "Transcription.h"
#include "audio/Sample.h"
#include "core/App.h"
#include "core/Extensions.h"
#include "core/PluginManager.h"
#include "ui/TrackActions.h"

#include <QCursor>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHash>
#include <optional>

namespace halfstar {

namespace {

const QString kPlugin = QStringLiteral("HalfstarTranscribe");

// The picked clip and the part of its sound that it plays
struct Picked { Clip clip; std::vector<float> mono; float sampleRate = 48000.f; transcriber::Place place; };

std::optional<Picked> pick() {
    auto& a = App::get();
    Picked out;
    double bpm = 120;
    {
        auto g = a.project().lock();
        const Project& p = a.project();
        const Clip* c = a.project().clip(a.selectedClip());
        if (!c || c->type != ClipType::Audio) {
            g.unlock();
            emit a.statusMessage(QStringLiteral("Click an audio clip in the Arrangement first: a voice you hummed, a bass you played, a beatbox."));
            return {};
        }
        out.clip = *c;
        bpm = c->tempoSync && c->sourceBpm > 1 ? c->sourceBpm : p.bpm;
        if (pluginOption(kPlugin, QStringLiteral("key")).toBool()) { out.place.scaleRoot = p.scaleRoot; out.place.scale = p.scale; }
    }
    const SamplePtr s = SampleCache::instance().get(out.clip.audioPath);
    if (!s) { emit a.statusMessage(QStringLiteral("The sound of this clip could not be read.")); return {}; }
    out.place.ticksPerSecond = bpm / 60.0 * PPQ;
    out.place.length = out.clip.length;
    out.place.transpose = int(std::lround(out.clip.pitch));
    static const QHash<QString, int> grids { { "1/8", PPQ / 2 }, { "1/16", PPQ / 4 }, { "1/32", PPQ / 8 } };
    out.place.grid = grids.value(pluginOption(kPlugin, QStringLiteral("quantize")).toString());
    out.sampleRate = s->sampleRate;
    const double perTick = s->sampleRate / out.place.ticksPerSecond;
    const int from = std::clamp(int(out.clip.offset * perTick), 0, s->frames()), to = std::clamp(int((out.clip.offset + out.clip.length) * perTick), from, s->frames());
    out.mono.reserve(size_t(to - from));
    for (int i = from; i < to; ++i) out.mono.push_back(0.5f * (s->left[size_t(i)] + s->right[size_t(i)]));
    return out;
}

// A new track with a clip at the same place as the audio
int write(Project& p, const Picked& from, InstrumentType type, const QString& name, std::vector<Note> notes) {
    Track& t = p.addTrack(TrackKind::Instrument, type, name);
    t.params = initialParams(type);
    const int id = t.id;
    const Clip& c = p.addNoteClip(id, from.clip.start, from.clip.length, from.clip.length);
    if (Pattern* pat = p.pattern(c.patternId)) pat->notes = std::move(notes);
    ++p.structureVersion;
    return id;
}

void done(int track, const QString& label, const QString& message) {
    auto& a = App::get();
    a.notifyChanged(true);
    a.selectTrack(track);
    a.commit(label);
    emit a.statusMessage(message);
}

void writeMelody() {
    const auto from = pick();
    if (!from) return;
    auto& a = App::get();
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    std::vector<Note> notes = transcriber::melodyNotes(transcriber::melody(from->mono, from->sampleRate), from->place);
    QGuiApplication::restoreOverrideCursor();
    if (notes.empty()) { emit a.statusMessage(QStringLiteral("No melody was heard in this clip. It works with one note at a time: a voice, a bass, a whistle.")); return; }
    const size_t count = notes.size();
    int track;
    {
        auto g = a.project().lock();
        const QString name = from->clip.name.isEmpty() ? QFileInfo(from->clip.audioPath).completeBaseName().left(18) : from->clip.name;
        track = write(a.project(), *from, InstrumentType::Synth, name + QStringLiteral(" notes"), std::move(notes));
    }
    done(track, QStringLiteral("Melody to notes"), QStringLiteral("%1 notes written on a new track, with a synth: drop any instrument on it.").arg(count));
}

void writeDrums() {
    const auto from = pick();
    if (!from) return;
    auto& a = App::get();
    const auto heard = transcriber::drums(from->mono, from->sampleRate);
    if (heard.empty()) { emit a.statusMessage(QStringLiteral("No drums were heard in this clip.")); return; }
    struct Row { transcriber::Drum drum; const char* name; const char* file; float volume; };
    static const Row rows[] = { { transcriber::Drum::Kick, "Kick", "Kick.wav", 0.8f }, { transcriber::Drum::Snare, "Snare", "Snare.wav", 0.8f }, { transcriber::Drum::Hat, "Hi-hat", "Closed Hat.wav", 0.55f } };
    const auto* kit = PluginManager::instance().find(QStringLiteral("HalfstarHipHopKit"));
    int first = 0;
    {
        auto g = a.project().lock();
        Project& p = a.project();
        for (const Row& r : rows) {
            std::vector<Note> notes = transcriber::drumNotes(heard, r.drum, 60, from->place);
            if (notes.empty()) continue;
            const int id = write(p, *from, InstrumentType::Sampler, QLatin1String(r.name), std::move(notes));
            Track* t = p.track(id);
            const QString path = kit ? kit->contentDir(QStringLiteral("Sounds/") + QLatin1String(r.file)) : QString();
            if (QFileInfo::exists(path)) t->samplePath = path;
            t->volume = r.volume;
            if (r.drum == transcriber::Drum::Hat) t->params[SamplerP::CutItself] = 1;
            if (!first) first = id;
        }
    }
    done(first, QStringLiteral("Drums to notes"), QStringLiteral("The kick, the snare and the hi-hat have their own tracks: change their sounds, or their steps in the Sequencer."));
}

} // namespace

class TranscribeModule : public Module {
public:
    void startup() override {
        auto& actions = Extensions::get().actions;
        actions.push_back({ kPlugin, QStringLiteral("Write its melody as notes"), QStringLiteral("piano"), QStringLiteral("audioclip"), QStringLiteral("Hum, sing, whistle or play one note at a time: any instrument can play it back"), [] { writeMelody(); } });
        actions.push_back({ kPlugin, QStringLiteral("Write its drums as notes"), QStringLiteral("grid"), QStringLiteral("audioclip"), QStringLiteral("A beatbox or a drum loop becomes a kick, a snare and a hi-hat"), [] { writeDrums(); } });
    }
};

HALFSTAR_IMPLEMENT_MODULE(TranscribeModule, "HalfstarTranscribe");

} // namespace halfstar
