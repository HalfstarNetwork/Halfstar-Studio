#include "ClipController.h"
#include "core/Beats.h"
#include "core/Warp.h"
#include "audio/SampleAnalysis.h"
#include "audio/SampleEdit.h"
#include "core/App.h"
#include "core/AudioCuts.h"
#include "core/Takes.h"
#include "core/Sampling.h"

#include <QCursor>
#include <QGuiApplication>
#include <QFileInfo>
#include <cmath>

namespace halfstar {

ClipController::ClipController(QObject* parent) : QObject(parent) {
    connect(&App::get(), &App::clipSelected, this, &ClipController::changed);
    connect(&App::get(), &App::projectChanged, this, &ClipController::changed);
}

template <class T> T ClipController::read(T none, const std::function<T(const Clip&)>& fn) const {
    auto& a = App::get();
    auto g = a.project().lock();
    const Clip* c = a.project().clip(a.selectedClip());
    return c ? fn(*c) : none;
}

void ClipController::edit(const QString& label, bool commit, bool structural, const std::function<void(Clip&)>& fn) {
    auto& a = App::get();
    {
        auto g = a.project().lock();
        for (const int id : a.selectedClips()) if (Clip* c = a.project().clip(id)) fn(*c);
        if (structural && commit) ++a.project().structureVersion;
    }
    if (commit) { a.notifyChanged(structural); a.commit(label); }
    else emit a.projectChanged();
}

int ClipController::count() const { return int(App::get().selectedClips().size()); }

QString ClipController::type() const {
    auto& a = App::get();
    auto g = a.project().lock();
    int seen = -1;
    for (const int id : a.selectedClips()) {
        const Clip* c = a.project().clip(id);
        if (!c) continue;
        if (seen >= 0 && seen != int(c->type)) return {};
        seen = int(c->type);
    }
    return seen < 0 ? QString() : QStringList { "notes", "audio", "automation" }[seen];
}

QString ClipController::name() const {
    return read<QString>({}, [](const Clip& c) {
        if (!c.name.isEmpty()) return c.name;
        if (c.type == ClipType::Audio) return QFileInfo(c.audioPath).completeBaseName();
        const Track* t = App::get().project().track(c.track);
        return t ? t->name : QString();
    });
}
void ClipController::setName(const QString& n) {
    if (n.trimmed() != name()) edit(QStringLiteral("Rename clip"), true, false, [n](Clip& c) { c.name = n.trimmed(); });
}

QString ClipController::place() const {
    return read<QString>({}, [](const Clip& c) {
        const double from = double(c.start) / barTicks() + 1, bars = double(c.length) / barTicks();
        return QStringLiteral("Bar %1 · %2 %3").arg(QString::number(from, 'g', 4), QString::number(bars, 'g', 3), bars == 1 ? QStringLiteral("bar") : QStringLiteral("bars"));
    });
}
QColor ClipController::color() const {
    return read<QColor>({}, [](const Clip& c) {
        const Track* t = App::get().project().track(c.track);
        return c.color.isValid() ? c.color : t ? t->color : QColor();
    });
}
bool ClipController::muted() const { return read<bool>(false, [](const Clip& c) { return c.muted; }); }
void ClipController::setMuted(bool on) { edit(QStringLiteral("Mute clip"), true, false, [on](Clip& c) { c.muted = on; }); }
int ClipController::transpose() const { return read<int>(0, [](const Clip& c) { return c.transpose; }); }
qreal ClipController::gain() const { return read<qreal>(0, [](const Clip& c) { return c.gain > 1e-3f ? 20.0 * std::log10(double(c.gain)) : -60.0; }); }
qreal ClipController::pitch() const { return read<qreal>(0, [](const Clip& c) { return qreal(c.pitch); }); }
qreal ClipController::fadeIn() const { return read<qreal>(0, [](const Clip& c) { return qreal(c.fadeIn) / PPQ; }); }
qreal ClipController::fadeOut() const { return read<qreal>(0, [](const Clip& c) { return qreal(c.fadeOut) / PPQ; }); }
bool ClipController::tempoSync() const { return read<bool>(false, [](const Clip& c) { return c.tempoSync; }); }
void ClipController::setTempoSync(bool on) { edit(QStringLiteral("Follow the tempo"), true, true, [on](Clip& c) { if (c.type == ClipType::Audio) c.tempoSync = on; }); }
int ClipController::takes() const { return read<int>(1, [](const Clip& c) { return c.type == ClipType::Audio ? c.takes : 1; }); }
int ClipController::take() const { return read<int>(0, [](const Clip& c) { return c.take; }); }
void ClipController::setTake(int take) {
    if (take != this->take()) edit(QStringLiteral("Take %1").arg(take + 1), true, false, [take](Clip& c) { if (c.takes > 1) takes::choose(c, take); });
}
qreal ClipController::tempo() const { return read<qreal>(0, [](const Clip& c) { return qreal(c.sourceBpm); }); }
bool ClipController::volumeLine() const {
    auto& a = App::get();
    auto g = a.project().lock();
    for (const int id : a.selectedClips()) if (const Clip* c = a.project().clip(id); c && c->type == ClipType::Audio && !c->points.empty()) return true;
    return false;
}

void ClipController::setVolumeLine(bool on) {
    if (on == volumeLine()) return;
    edit(on ? QStringLiteral("Volume line") : QStringLiteral("Remove the volume line"), true, false, [on](Clip& c) {
        if (c.type != ClipType::Audio) return;
        if (!on) c.points.clear();
        else if (c.points.empty()) cuts::startLine(c);
    });
    if (on) emit App::get().statusMessage(QStringLiteral("Click the line to add a point and drag it. Double-click a point to remove it, right-click it for an exact value."));
}

bool ClipController::linked() const {
    return read<bool>(false, [](const Clip& c) { return c.type == ClipType::Notes && App::get().project().linkedCount(c.patternId) > 1; });
}
QStringList ClipController::palette() const {
    QStringList l;
    for (int i = 0; i < 12; ++i) l << Project::paletteColor(i).name();
    return l;
}

void ClipController::set(const QString& key, qreal value, bool commit) {
    if (key == QStringLiteral("transpose")) edit(QStringLiteral("Transpose clip"), commit, false, [=](Clip& c) { c.transpose = std::clamp(int(std::round(value)), -48, 48); });
    else if (key == QStringLiteral("gain")) edit(QStringLiteral("Clip gain"), commit, false, [=](Clip& c) { c.gain = value <= -59.5 ? 0.f : float(std::pow(10.0, std::clamp(value, -60.0, 12.0) / 20.0)); });
    else if (key == QStringLiteral("pitch")) edit(QStringLiteral("Clip pitch"), commit, true, [=](Clip& c) { c.pitch = float(std::clamp(value, -24.0, 24.0)); });
    else if (key == QStringLiteral("fadeIn")) edit(QStringLiteral("Fade in"), commit, false, [=](Clip& c) { c.fadeIn = std::clamp(int(value * PPQ), 0, std::max(0, c.length - c.fadeOut)); });
    else if (key == QStringLiteral("fadeOut")) edit(QStringLiteral("Fade out"), commit, false, [=](Clip& c) { c.fadeOut = std::clamp(int(value * PPQ), 0, std::max(0, c.length - c.fadeIn)); });
    else if (key == QStringLiteral("tempo") && commit) edit(QStringLiteral("Tempo of the loop"), true, true, [=](Clip& c) { if (c.type == ClipType::Audio) sampling::setClipTempo(c, value); });
}

void ClipController::setColor(const QString& color) {
    const QColor c(color);
    edit(QStringLiteral("Clip colour"), true, false, [&](Clip& clip) { clip.color = color.isEmpty() ? QColor() : c; });
}

void ClipController::makeUnique() {
    auto& a = App::get();
    { auto g = a.project().lock(); for (const int id : a.selectedClips()) if (const Clip* c = a.project().clip(id); c && c->type == ClipType::Notes) a.project().makeUnique(id); }
    a.notifyChanged(false);
    a.commit(QStringLiteral("Make unique"));
}

// ---------------------------------------------------------------------------
// The sound of audio clips
// ---------------------------------------------------------------------------
std::vector<ClipController::Heard> ClipController::heard() {
    auto& a = App::get();
    std::vector<Heard> out;
    {
        auto g = a.project().lock();
        for (const int id : a.selectedClips()) if (const Clip* c = a.project().clip(id); c && c->type == ClipType::Audio) out.push_back({ *c, nullptr });
    }
    for (Heard& h : out) h.sound = SampleCache::instance().get(h.clip.audioPath);
    std::erase_if(out, [](const Heard& h) { return !h.sound; });
    return out;
}

static QString keyName(const analysis::Key& k) { return noteName(k.root).chopped(1) + QLatin1Char(' ') + scaleName(k.scale).toLower(); }

void ClipController::findTempo() {
    auto& a = App::get();
    double wanted;
    { auto g = a.project().lock(); wanted = a.project().bpm; }
    QStringList said;
    bool any = false;
    for (const Heard& h : heard()) {
        const auto t = analysis::tempo(*h.sound, wanted);
        if (t.bpm <= 0) continue;
        said << QString::number(t.bpm, 'f', t.bpm == std::round(t.bpm) ? 0 : 1);
        auto g = a.project().lock();
        Clip* c = a.project().clip(h.clip.id);
        if (!c) continue;
        sampling::setClipTempo(*c, t.bpm);
        c->tempoSync = true;
        any = true;
    }
    if (!any) { emit a.statusMessage(QStringLiteral("No regular beat was heard in this sound.")); return; }
    a.notifyChanged(true);
    a.commit(QStringLiteral("Find the tempo"));
    emit a.statusMessage(QStringLiteral("Tempo of the loop: %1 BPM. Counted twice too fast or too slow? Use Half or Double.").arg(said.join(QStringLiteral(", "))));
}

void ClipController::useTempoForProject() {
    auto& a = App::get();
    const double bpm = tempo();
    if (bpm < 40 || bpm > 300) return;
    { auto g = a.project().lock(); a.project().bpm = bpm; }
    a.notifyChanged(true);
    a.commit(QStringLiteral("Tempo"));
    emit a.statusMessage(QStringLiteral("The project is now at %1 BPM.").arg(bpm, 0, 'g', 5));
}

void ClipController::songFollows(const QString& change) {
    auto& a = App::get();
    const auto sounds = heard();
    const int current = a.selectedClip();
    const auto it = std::find_if(sounds.begin(), sounds.end(), [&](const Heard& h) { return h.clip.id == current; });
    if (it == sounds.end()) return;
    // Finding them takes a moment: kept, for the corrections that come after
    static QString known;
    static std::vector<beats::Beat> found;
    if (known != it->clip.audioPath || change.isEmpty()) {
        double around;
        { auto g = a.project().lock(); around = a.project().tempoAt(it->clip.start); }
        QGuiApplication::setOverrideCursor(Qt::WaitCursor);
        // The tempo of a new project means nothing
        found = beats::find(*it->sound, around == 120 ? 110 : around);
        QGuiApplication::restoreOverrideCursor();
        known = it->clip.audioPath;
    }
    if (found.empty()) { known.clear(); emit a.statusMessage(QStringLiteral("No regular beat was heard in this sound.")); return; }
    std::vector<int> together;
    for (const Heard& h : sounds) together.push_back(h.clip.id);
    double slowest = 1e9, fastest = 0;
    {
        auto g = a.project().lock();
        Project& p = a.project();
        const Clip* c = p.clip(current);
        if (!c) return;
        const int inBar = std::max(1, p.meter.barTicks() / p.meter.pulseTicks());
        // Counted in half beats: how many of them make a beat, and the one that the first bar begins on
        const std::vector<beats::Beat> halves = beats::twice(found);
        int step = 2, from = 2 * beats::firstOfBar(found, inBar);
        if (!change.isEmpty()) {
            step = 0;
            const double pulse = p.tempoMap().secondsBetween(c->start, c->start + c->length) / c->length * p.meter.pulseTicks();
            for (const int way : { 2, 4, 1 }) for (int k = 0; k < way && !step; ++k) {
                const auto beats = beats::every(halves, way, k);
                if (beats.size() < 2 || std::abs(std::log2((beats.back().at - beats.front().at) / double(beats.size() - 1) / pulse)) > 0.3) continue;
                if (const int now = beats::firstNow(p, *c, beats); now >= 0) { step = way; from = k + now * way; }
            }
            if (!step) { emit a.statusMessage(QStringLiteral("The song does not follow this sound yet: choose “Find its beats” first.")); return; }
            if (change == QStringLiteral("later")) from += step;
            else if (change == QStringLiteral("off")) from += std::max(1, step / 2);
            else {
                const int next = change == QStringLiteral("half") ? step * 2 : step / 2;
                if (next < 1 || next > 4) { emit a.statusMessage(QStringLiteral("It cannot be counted any %1.").arg(next < 1 ? QStringLiteral("faster") : QStringLiteral("slower"))); return; }
                step = next;
            }
        }
        const auto count = beats::every(halves, step, from % step);
        const int first = from / step;
        if (!beats::follow(p, current, count, first, together)) { emit a.statusMessage(QStringLiteral("This sound is too short: there must be two bars at least.")); return; }
        const Clip* now = p.clip(current);
        slowest = fastest = p.tempoAt(now->start);
        for (const TempoPoint& t : p.tempos) if (t.tick >= now->start && t.tick < now->start + now->length) { slowest = std::min(slowest, t.bpm); fastest = std::max(fastest, t.bpm); }
    }
    a.engine().syncRuntime();
    a.notifyChanged(true);
    a.commit(QStringLiteral("The song follows a recording"));
    const QString tempo = fastest - slowest < 0.5 ? QStringLiteral("%1 BPM").arg(0.5 * (slowest + fastest), 0, 'f', 1) : QStringLiteral("%1 to %2 BPM").arg(slowest, 0, 'f', 0).arg(fastest, 0, 'f', 0);
    emit a.statusMessage(QStringLiteral("The bars and the metronome go with this sound now, %1. If a bar does not begin where it should: Sound › The song follows it.").arg(tempo));
}

void ClipController::tuneToProject() {
    auto& a = App::get();
    int root;
    ScaleType scale;
    { auto g = a.project().lock(); root = a.project().scaleRoot; scale = a.project().scale; }
    if (scale == ScaleType::None) { emit a.statusMessage(QStringLiteral("The project has no key yet: choose one in the Piano roll, or use the key of this sound.")); return; }
    QStringList said;
    for (const Heard& h : heard()) {
        const auto k = analysis::key(*h.sound);
        if (!k.valid()) continue;
        const int by = analysis::semitonesTo(k, root, scale);
        said << QStringLiteral("%1, %2%3 semitones").arg(keyName(k), by > 0 ? QStringLiteral("+") : QString()).arg(by);
        auto g = a.project().lock();
        if (Clip* c = a.project().clip(h.clip.id)) c->pitch = float(by);
    }
    if (said.isEmpty()) { emit a.statusMessage(QStringLiteral("No clear key was heard in this sound (drums and noises have none).")); return; }
    a.notifyChanged(true);
    a.commit(QStringLiteral("Tune to the project"));
    emit a.statusMessage(QStringLiteral("The sound is in %1.").arg(said.join(QStringLiteral(" · "))));
}

void ClipController::useKeyForProject() {
    auto& a = App::get();
    for (const Heard& h : heard()) {
        auto k = analysis::key(*h.sound);
        if (!k.valid()) continue;
        k.root = ((k.root + int(std::lround(h.clip.pitch))) % 12 + 12) % 12;
        { auto g = a.project().lock(); a.project().scaleRoot = k.root; a.project().scale = k.scale; }
        a.notifyChanged(false);
        a.commit(QStringLiteral("Key of the project"));
        emit a.statusMessage(QStringLiteral("The project is now in %1.").arg(keyName(k)));
        return;
    }
    emit a.statusMessage(QStringLiteral("No clear key was heard in this sound (drums and noises have none)."));
}

void ClipController::reverse() {
    auto& a = App::get();
    QString err;
    bool any = false;
    for (const Heard& h : heard()) {
        const QString path = edit::save(*edit::reverse(*h.sound), h.clip.audioPath, a.engine().recordingsDir(), &err);
        if (path.isEmpty()) { emit a.statusMessage(err); return; }
        auto g = a.project().lock();
        Clip* c = a.project().clip(h.clip.id);
        if (!c) continue;
        // The name of the file changes, not the one shown
        if (c->name.isEmpty()) c->name = QFileInfo(h.clip.audioPath).completeBaseName();
        sampling::reverseClip(*c, path, h.sound->seconds(), a.project().tempoAt(c->start));
        any = true;
    }
    if (!any) return;
    { auto g = a.project().lock(); ++a.project().structureVersion; }
    a.notifyChanged(true);
    a.commit(QStringLiteral("Reverse"));
}

void ClipController::tighten(int ticks, double strength) {
    auto& a = App::get();
    bool any = false;
    int count = 0;
    for (const Heard& h : heard()) {
        const auto begins = ticks > 0 ? warp::onsets(*h.sound) : std::vector<double> {};
        auto g = a.project().lock();
        Clip* c = a.project().clip(h.clip.id);
        if (!c) continue;
        if (!ticks) { any |= !c->warp.empty(); c->warp.clear(); continue; }
        if (!warp::tighten(*c, begins, ticks, strength, a.project().tempoAt(c->start))) continue;
        any = true;
        count += int(c->warp.size());
    }
    if (!any) { emit a.statusMessage(ticks ? QStringLiteral("No separate hits or notes were heard in this sound.") : QStringLiteral("It is already as it was recorded.")); return; }
    a.notifyChanged(true);
    a.commit(ticks ? QStringLiteral("Tighten the timing") : QStringLiteral("Timing as recorded"));
    if (ticks) emit a.statusMessage(QStringLiteral("%1 hits are on the grid. Drag the small triangles under the waveform to correct one, double-click to remove or add one.").arg(count));
}

QVariantList ClipController::guides() const {
    auto& a = App::get();
    auto g = a.project().lock();
    const Project& p = a.project();
    QVariantList out;
    for (const Track& t : p.tracks) {
        if (t.kind != TrackKind::Audio) continue;
        bool together = false, own = false;
        for (const int id : a.selectedClips()) {
            const Clip* c = a.project().clip(id);
            if (!c || c->type != ClipType::Audio) continue;
            own |= c->track == t.id;
            for (const Clip& o : p.clips) together |= o.track == t.id && o.type == ClipType::Audio && !o.muted && o.start < c->start + c->length && c->start < o.start + o.length;
        }
        if (together && !own) out.append(QVariantMap { { "track", t.id }, { "name", t.name } });
    }
    return out;
}

void ClipController::follow(int track) {
    auto& a = App::get();
    std::vector<Clip> guides;
    std::vector<double> bpms;
    { auto g = a.project().lock(); for (const Clip& c : a.project().clips) if (c.track == track && c.type == ClipType::Audio && !c.muted) { guides.push_back(c); bpms.push_back(a.project().tempoAt(c.start)); } }
    std::vector<double> places;
    for (size_t i = 0; i < guides.size(); ++i)
        if (const SamplePtr s = SampleCache::instance().get(guides[i].audioPath)) for (const double at : warp::placesOf(guides[i], warp::onsets(*s), bpms[i])) places.push_back(at);
    std::sort(places.begin(), places.end());
    int count = 0;
    for (const Heard& h : heard()) {
        const auto begins = warp::onsets(*h.sound);
        auto g = a.project().lock();
        if (Clip* c = a.project().clip(h.clip.id); c && c->track != track && warp::follow(*c, begins, places, a.project().tempoAt(c->start))) count += int(c->warp.size());
    }
    if (!count) { emit a.statusMessage(QStringLiteral("These two sounds have nothing that begins at nearly the same time.")); return; }
    a.notifyChanged(true);
    a.commit(QStringLiteral("Follow the timing of another voice"));
    emit a.statusMessage(QStringLiteral("%1 words or notes begin together now. Drag the small triangles under the waveform to correct one.").arg(count));
}

void ClipController::normalize() {
    auto& a = App::get();
    bool any = false;
    for (const Heard& h : heard()) {
        auto g = a.project().lock();
        Clip* c = a.project().clip(h.clip.id);
        if (!c) continue;
        const double all = std::max(1, sampling::sourceTicks(*c, h.sound->seconds(), a.project().tempoAt(c->start)));
        const float peak = edit::peak(*h.sound, c->offset / all, (c->offset + c->length) / all);
        if (peak < 1e-4f) continue;
        c->gain = std::min(3.98f, 0.98f / peak);    // +12 dB, as the gain of a clip
        any = true;
    }
    if (!any) return;
    a.notifyChanged(false);
    a.commit(QStringLiteral("Normalize"));
}

void ClipController::sliceToSampler() {
    auto& a = App::get();
    int track = 0;
    for (const Heard& h : heard()) {
        const auto slices = SampleCache::detectTransients(*h.sound, 64);
        auto g = a.project().lock();
        if (const int id = sampling::clipToSampler(a.project(), h.clip.id, slices, h.sound->seconds())) track = id;
    }
    if (!track) { emit a.statusMessage(QStringLiteral("Nothing to slice: no separate hits were heard in this sound.")); return; }
    a.notifyChanged(true);
    a.selectTrack(track);
    int clip = 0;
    { auto g = a.project().lock(); for (const Clip& c : a.project().clips) if (c.track == track) clip = c.id; }
    a.selectClip(clip);
    a.commit(QStringLiteral("Slice to a sampler"));
    emit a.statusMessage(QStringLiteral("Every slice is a note of the new sampler track. The audio clip is muted."));
}

void ClipController::removeSilences() {
    auto& a = App::get();
    clips::Ids now = a.selectedClips();
    int cut = 0;
    for (const Heard& h : heard()) {
        double bpm;
        { auto g = a.project().lock(); bpm = a.project().tempoAt(h.clip.start); }
        const auto parts = cuts::phrases(h.clip, *h.sound, bpm);
        if (parts.empty() || (parts.size() == 1 && parts[0] == cuts::Part { h.clip.offset, h.clip.offset + h.clip.length })) continue;
        auto g = a.project().lock();
        now.merge(cuts::keep(a.project(), h.clip.id, parts));
        ++cut;
    }
    if (!cut) { emit a.statusMessage(QStringLiteral("No silence was found in this sound.")); return; }
    a.selectClips(now);
    a.notifyChanged(true);
    a.commit(QStringLiteral("Remove silences"));
    emit a.statusMessage(QStringLiteral("%1 clips are left. Was something cut? Drag the edge of a clip: the sound is still there.").arg(now.size()));
}

void ClipController::crossfade() {
    auto& a = App::get();
    std::map<int, int> lengths;
    const auto all = heard();
    int joints;
    {
        auto g = a.project().lock();
        for (const Heard& h : all) lengths[h.clip.id] = sampling::sourceTicks(h.clip, h.sound->seconds(), a.project().tempoAt(h.clip.start));
        joints = cuts::crossfade(a.project(), a.selectedClips(), lengths);
    }
    if (!joints) { emit a.statusMessage(QStringLiteral("Select audio clips of one track that overlap or touch each other.")); return; }
    a.notifyChanged(true);
    a.commit(QStringLiteral("Crossfade"));
}

void ClipController::join() {
    auto& a = App::get();
    const clips::Ids ids = a.selectedClips();
    std::set<int> notes, audio;
    bool frozen = false;
    {
        auto g = a.project().lock();
        for (const int id : ids) if (const Clip* c = a.project().clip(id)) {
            if (c->type == ClipType::Notes) notes.insert(c->track);
            if (c->type != ClipType::Audio) continue;
            audio.insert(c->track);
            if (const Track* t = a.project().track(c->track)) frozen |= !t->frozen.isEmpty();
        }
    }
    if (frozen) { emit a.statusMessage(QStringLiteral("Unfreeze the track first.")); return; }
    clips::Ids made;
    QString error;
    for (const int t : audio) if (const int id = cuts::joinAudio(ids, t, &error)) made.insert(id);
    { auto g = a.project().lock(); for (const int t : notes) if (const int id = cuts::joinNotes(a.project(), ids, t)) made.insert(id); }
    if (made.empty()) { emit a.statusMessage(error.isEmpty() ? QStringLiteral("Select several clips of one track to join them.") : error); return; }
    a.selectClips(made);
    a.notifyChanged(true);
    a.commit(QStringLiteral("Join clips"));
}

void ClipController::open() { App::get().openPianoRoll(App::get().selectedClip()); }

} // namespace halfstar
