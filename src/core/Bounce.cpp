#include "Bounce.h"
#include "App.h"
#include "Modulation.h"
#include "audio/Sample.h"

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <algorithm>
#include <cmath>

namespace halfstar::bounce {

static constexpr float SILENCE = 1e-5f;

static QString newFile(QString name) {
    name.replace(QRegularExpression(QStringLiteral("[^\\w\\- ]")), QStringLiteral("_"));
    const QDir dir(App::get().engine().recordingsDir());
    for (int i = 1;; ++i)
        if (const QString path = dir.filePath(QStringLiteral("Bounced %1 %2.wav").arg(name).arg(i)); !QFileInfo::exists(path)) return path;
}

// The audio track of what was already bounced from this one, right under it, when it has room there
static Track* audioUnder(Project& p, const Track& t, int from, int to) {
    const size_t at = size_t(p.trackIndex(t.id)) + 1;
    if (at >= p.tracks.size()) return nullptr;
    Track& below = p.tracks[at];
    if (below.kind != TrackKind::Audio || below.name != t.name + QStringLiteral(" audio") || !below.effects.empty()) return nullptr;
    const bool taken = std::any_of(p.clips.begin(), p.clips.end(), [&](const Clip& c) { return c.track == below.id && c.type == ClipType::Audio && c.start < to && c.start + c.length > from; });
    return taken ? nullptr : &below;
}

// Same place in the mix as the track it comes from
static int addAudioTrack(Project& p, const Track& t) {
    const Track source = t;
    Track n;
    n.id = p.newId();
    n.kind = TrackKind::Audio;
    n.name = p.uniqueTrackName(source.name + QStringLiteral(" audio"));
    n.color = source.color;
    n.volume = source.volume;
    n.pan = source.pan;
    n.delay = source.delay;
    n.solo = source.solo;
    n.output = source.output;
    n.sends = source.sends;
    // Under it; a group keeps its tracks right after it, so what it gives goes before
    const int id = p.insertTrack(p.trackIndex(source.id) + (source.kind == TrackKind::Bus ? 0 : 1), n);
    // The automation of its fader too
    QStringList knobs { QStringLiteral("vol"), QStringLiteral("pan") };
    for (const Send& s : n.sends) knobs << QStringLiteral("send/%1").arg(s.target);
    for (const QString& knob : knobs) {
        const QString from = QStringLiteral("tr/%1/%2").arg(source.id).arg(knob), to = QStringLiteral("tr/%1/%2").arg(id).arg(knob);
        modulation::copyLinks(p, from, to);
        for (size_t i = 0, count = p.clips.size(); i < count; ++i) {
            if (p.clips[i].type != ClipType::Automation || p.clips[i].paramId != from) continue;
            Clip copy = p.clips[i];
            copy.id = p.newId();
            copy.track = id;
            copy.paramId = to;
            p.clips.push_back(copy);
        }
        if (source.automation.contains(from)) p.track(id)->automation << to;
    }
    return id;
}

static int run(int trackId, int clipId, const std::function<bool(double)>& progress, QString* error) {
    auto& a = App::get();
    a.engine().storePluginStates();
    AudioEngine::ExportOptions opt;
    QString name;
    {
        auto g = a.project().lock();
        const Project& p = a.project();
        if (clipId) {
            const auto c = std::find_if(p.clips.begin(), p.clips.end(), [clipId](const Clip& x) { return x.id == clipId; });
            if (c == p.clips.end() || c->type == ClipType::Automation) return 0;
            trackId = c->track;
            opt.part = AudioEngine::ExportOptions::Part::Range;
            opt.from = c->start;
            opt.to = c->start + c->length;
            opt.onlyClip = clipId;
        }
        const Track* t = p.track(trackId);
        if (!t || trackId == MASTER_ID) return 0;
        if (clipId && !t->frozen.isEmpty()) { if (error) *error = QStringLiteral("Unfreeze its track first."); return 0; }
        name = t->name;
    }
    std::vector<float> L, R;
    opt.track = trackId;
    opt.trackL = &L;
    opt.trackR = &R;
    opt.tailSeconds = 8;
    if (!a.engine().exportSong(opt, progress, error)) return 0;

    // Without the silence around: from the bar of the first sound to where nothing is heard any more
    const auto silent = [&](size_t i) { return std::abs(L[i]) < SILENCE && std::abs(R[i]) < SILENCE; };
    size_t end = L.size(), first = 0;
    while (end > 0 && silent(end - 1)) --end;
    if (!end) { if (error) *error = QStringLiteral("Nothing is heard there."); return 0; }
    while (silent(first)) ++first;
    const double rate = a.engine().sampleRate();
    const TempoMap tempo = [&] { auto g = a.project().lock(); return a.project().tempoMap(); }();
    const int start = clipId ? opt.from : int(tempo.tickAt(double(first) / rate) + 0.01) / barTicks() * barTicks();
    const size_t cut = size_t(std::clamp<long long>(std::llround(tempo.secondsBetween(opt.from, start) * rate), 0, (long long)first));
    const QString path = newFile(name);
    if (!SampleCache::writeWav(path, L.data() + cut, R.data() + cut, int(end - cut), int(rate), 32, error)) return 0;

    int made;
    {
        auto g = a.project().lock();
        Project& p = a.project();
        Track* t = p.track(trackId);
        if (!t) return 0;
        Clip c;
        c.id = p.newId();
        c.type = ClipType::Audio;
        c.start = start;
        // (with room for the short fade that ends every clip)
        c.length = std::max(1, int(std::ceil(tempo.after(start, double(end - cut) / rate + 0.004) - start)));
        c.audioPath = path;
        c.name = name;
        // It follows the tempo when it changes afterwards; over a change of tempo, it is right as it is
        c.tempoSync = tempo.steady(c.start, c.start + c.length);
        c.sourceBpm = tempo.bpmAt(c.start);
        const Track* under = clipId ? audioUnder(p, *t, c.start, c.start + c.length) : nullptr;
        c.track = under ? under->id : addAudioTrack(p, *t);
        made = c.id;
        if (clipId) {
            if (Clip* from = p.clip(clipId)) from->muted = true;
        } else {
            p.track(trackId)->muted = true;
            // What listened to the track listens to its recording
            const float before = float(p.trackIndex(trackId) + 1), now = float(p.trackIndex(c.track) + 1);
            for (Track& other : p.tracks)
                for (EffectSlot& e : other.effects)
                    if (const int i = sidechainParam(e.type); i >= 0 && i < int(e.params.size()) && e.params[size_t(i)] == before) e.params[size_t(i)] = now;
        }
        p.clips.push_back(c);
        ++p.structureVersion;
    }
    a.notifyChanged(true);
    a.selectClip(made);
    a.commit(clipId ? QStringLiteral("Bounce clip") : QStringLiteral("Bounce track"));
    return made;
}

int track(int id, const std::function<bool(double)>& progress, QString* error) { return run(id, 0, progress, error); }
int clip(int id, const std::function<bool(double)>& progress, QString* error) { return run(0, id, progress, error); }

} // namespace halfstar::bounce
