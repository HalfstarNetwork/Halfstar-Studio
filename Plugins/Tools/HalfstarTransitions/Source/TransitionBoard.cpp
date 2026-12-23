#include "TransitionBoard.h"
#include "audio/Sample.h"
#include "core/App.h"

#include <QCursor>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <algorithm>
#include <cmath>

namespace halfstar {

using sweeps::Kind;

static const QString kTrack = QStringLiteral("Transitions");

QStringList TransitionBoard::places() const {
    QStringList out;
    const int bar = barTicks();
    for (const Place& p : m_places) out << (p.name.isEmpty() ? QStringLiteral("Bar %1").arg(p.tick / bar + 1) : QStringLiteral("%1, bar %2").arg(p.name).arg(p.tick / bar + 1));
    if (moves()) out << QStringLiteral("The end of the song");
    return out;
}

QStringList TransitionBoard::targets() const {
    QStringList out;
    for (const Target& t : m_targets) out << t.name;
    return out;
}

// What a fade out is for, most of the time
void TransitionBoard::endSong() {
    m_place = int(m_places.size());
    m_target = 0;
}

void TransitionBoard::setKind(int k) {
    const bool same = k == m_kind;
    m_kind = std::clamp(k, 0, sounds() + int(moves::Move::Count) - 1);
    if (same) return;
    m_problem.clear();
    if (!moves()) {
        if (atEnd()) m_place = std::max(0, m_place - 1);
        emit changed();
        return;
    }
    // As long as it usually is
    using moves::Move;
    const Move move = Move(m_kind - sounds());
    m_length = move == Move::Throw || move == Move::Stop ? 0 : move == Move::Thin || move == Move::Wash ? 3 : move == Move::FadeOut ? 5 : 4;
    if (move == Move::FadeOut) endSong();
    emit changed();
}

QString TransitionBoard::part() const { return m_place >= 0 && m_place < int(m_places.size()) ? m_places[size_t(m_place)].name : QString(); }

int TransitionBoard::alike() const {
    const QString name = part();
    return name.isEmpty() ? 0 : int(std::count_if(m_places.begin(), m_places.end(), [&](const Place& p) { return p.name == name; }));
}

void TransitionBoard::setPlace(int i) {
    if (i < 0 || i >= int(m_places.size()) + int(moves())) return;
    m_place = i;
    emit changed();
}

QVariantList TransitionBoard::kinds() const {
    const auto kind = [](const QString& name, const QString& hint) { return QVariantMap { { "name", name }, { "hint", hint } }; };
    return { kind(QStringLiteral("Rising noise"), QStringLiteral("Before the part: a breath that climbs and opens")),
             kind(QStringLiteral("Rising tone"), QStringLiteral("Before the part: a synth that climbs two octaves, to the key of the song")),
             kind(QStringLiteral("Reversed echo"), m_sourceName.isEmpty() ? QStringLiteral("Before the part: the echo of a track, backwards. Select a track first")
                                                                         : QStringLiteral("Before the part: the echo of what “%1” plays there, backwards").arg(m_sourceName)),
             kind(QStringLiteral("Fall"), QStringLiteral("On the first beat: a noise that goes down and away")),
             kind(QStringLiteral("Impact"), QStringLiteral("On the first beat: a deep hit, tuned to the key of the song")),
             kind(QStringLiteral("Filter opens"), QStringLiteral("Muffled as behind a door, then clearer and clearer until the part begins")),
             kind(QStringLiteral("Bass leaves"), QStringLiteral("The low notes go away little by little, and are back on the first beat: it lands harder")),
             kind(QStringLiteral("Fade in"), QStringLiteral("From silence to its own volume")),
             kind(QStringLiteral("Fade out"), QStringLiteral("Down to silence: the end of a song, or a track that makes room")),
             kind(QStringLiteral("Echo on the end"), QStringLiteral("The last word or the last hit goes to an echo that goes on into the part")),
             kind(QStringLiteral("Into the distance"), QStringLiteral("More and more reverb, and dry again on the first beat")),
             kind(QStringLiteral("Turntable stops"), QStringLiteral("Slower and lower until it stands still, as when a hand holds the record")) };
}

QStringList TransitionBoard::lengths() const {
    return { QStringLiteral("1 beat"), QStringLiteral("Half a bar"), QStringLiteral("1 bar"), QStringLiteral("2 bars"), QStringLiteral("4 bars"), QStringLiteral("8 bars") };
}

void TransitionBoard::start() {
    auto& a = App::get();
    {
        auto g = a.project().lock();
        const Project& p = a.project();
        m_places.clear();
        for (const Marker& m : p.markers) m_places.push_back({ m.tick, m.name });
        // Without names, the bars of the loop section and what comes after it
        if (m_places.empty()) for (const int t : { p.loopStart, p.loopEnd }) m_places.push_back({ t, {} });
        const Track* t = p.track(a.selectedTrack());
        m_source = t && a.selectedTrack() != MASTER_ID && t->name != kTrack ? a.selectedTrack() : 0;
        m_sourceName = m_source ? t->name : QString();
        m_targets = { { MASTER_ID, QStringLiteral("Everything") } };
        m_target = 0;
        for (const Track& o : p.tracks) {
            if (o.name.startsWith(kTrack) || moves::isOurs(o)) continue;
            if (o.id == m_source) m_target = int(m_targets.size());
            m_targets.push_back({ o.id, o.name });
        }
        m_end = p.songLengthTicks();
        // The part that comes next
        const double now = a.engine().positionTicks();
        m_place = int(m_places.size()) - 1;
        for (int i = m_place; i >= 0; --i) if (m_places[size_t(i)].tick > now) m_place = i;
    }
    if (m_kind == sounds() + int(moves::Move::FadeOut)) endSong();
    m_problem.clear();
    emit changed();
    emit openRequested();
}

int TransitionBoard::lengthTicks(const Project& p) const {
    const int bar = p.meter.barTicks();
    const int ticks[] = { p.meter.pulseTicks(), bar / 2, bar, 2 * bar, 4 * bar, 8 * bar };
    return ticks[std::clamp(m_length, 0, 5)];
}

TransitionBoard::Made TransitionBoard::make(int tick) {
    auto& a = App::get();
    const Kind kind = Kind(std::clamp(m_kind, 0, int(Kind::Count) - 1));
    Made out;
    double seconds;
    int key, beat;
    {
        auto g = a.project().lock();
        const Project& p = a.project();
        beat = p.meter.pulseTicks();
        out.length = lengthTicks(p);
        if (sweeps::before(kind)) out.length = std::min(out.length, tick);      // not before the song
        out.start = sweeps::before(kind) ? tick - out.length : tick;
        if (out.length < TICKS_PER_STEP) { m_problem = QStringLiteral("There is no room before the first bar of the song."); return out; }
        const TempoMap tempo = p.tempoMap();
        seconds = tempo.secondsBetween(out.start, out.start + out.length);
        key = 60 + p.scaleRoot;
    }
    if (kind == Kind::Echo && !m_source) { m_problem = QStringLiteral("Select the track whose echo you want, then open this window again."); return out; }
    const float rate = a.engine().sampleRate();
    // The same sound serves for several places
    QString from = QStringLiteral("%1/%2/%3").arg(int(kind)).arg(qint64(seconds * rate)).arg(key);
    if (kind != Kind::Echo)
        for (const auto& [what, path] : m_files) if (what == from && QFileInfo::exists(path)) { out.path = path; return out; }
    sweeps::Stereo sound;
    if (kind == Kind::Echo) {
        std::vector<float> L, R;
        AudioEngine::ExportOptions o;
        o.part = AudioEngine::ExportOptions::Part::Range;
        o.from = tick;
        o.to = tick + beat;
        o.track = m_source;
        o.trackL = &L;
        o.trackR = &R;
        o.tailSeconds = 0;
        a.engine().storePluginStates();
        QString error;
        if (!a.engine().exportSong(o, [](double) { return true; }, &error)) { m_problem = error; return out; }
        float loudest = 0;
        for (size_t i = 0; i < L.size(); ++i) loudest = std::max({ loudest, std::abs(L[i]), std::abs(R[i]) });
        if (loudest < 1e-4f) { m_problem = QStringLiteral("“%1” plays nothing on the first beat of this part. Select another track.").arg(m_sourceName); return out; }
        sound = sweeps::reversedEcho({ std::move(L), std::move(R) }, seconds, rate);
    } else sound = sweeps::make(kind, seconds, rate, key);
    static const char* names[] = { "Rising noise", "Rising tone", "Reversed echo", "Fall", "Impact" };
    const QDir dir(a.engine().recordingsDir());
    QString path;
    for (int i = 1; path.isEmpty() || QFileInfo::exists(path); ++i) path = dir.filePath(QStringLiteral("%1 %2.wav").arg(QLatin1String(names[int(kind)])).arg(i));
    QString error;
    if (!SampleCache::writeWav(path, sound.left.data(), sound.right.data(), int(sound.left.size()), int(std::lround(rate)), 24, &error)) { m_problem = error; return out; }
    if (kind != Kind::Echo) m_files.push_back({ from, path });
    out.path = path;
    return out;
}

void TransitionBoard::listen() {
    if (m_places.empty() || moves()) return;
    m_problem.clear();
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    const Made made = make(m_places[size_t(m_place)].tick);
    QGuiApplication::restoreOverrideCursor();
    emit changed();
    if (!made.path.isEmpty()) App::get().engine().previewSample(made.path);
}

void TransitionBoard::stop() { App::get().engine().stopPreview(); }

bool TransitionBoard::addMove(const std::vector<int>& where) {
    auto& a = App::get();
    if (m_target < 0 || m_target >= int(m_targets.size())) return false;
    const Target target = m_targets[size_t(m_target)];
    int count, first;
    {
        auto g = a.project().lock();
        const std::vector<int> places = atEnd() ? std::vector<int> { m_end } : where;
        const int length = lengthTicks(a.project());
        first = places.front();
        count = moves::write(a.project(), moves::Move(m_kind - sounds()), target.track, places, length, atEnd(), &m_problem);
        first = std::max(0, first - length);
    }
    if (!count) { emit changed(); return false; }
    if (!a.engine().isPlaying()) a.engine().setPosition(first);      // to hear it at once
    a.notifyChanged(true);
    a.commit(QStringLiteral("Add a movement"));
    emit a.statusMessage(QStringLiteral("Press play to hear it. Its curve is under “%1” in the Arrangement, to be changed or removed as any clip.").arg(target.track == MASTER_ID ? QStringLiteral("Master") : target.name));
    emit changed();
    return true;
}

bool TransitionBoard::add() {
    if (m_places.empty()) return false;
    m_problem.clear();
    auto& a = App::get();
    std::vector<int> where;
    for (size_t i = 0; i < m_places.size(); ++i)
        if (int(i) == m_place || (m_everywhere && !part().isEmpty() && m_places[i].name == part())) where.push_back(m_places[i].tick);
    if (moves()) return addMove(where);
    std::vector<Made> made;
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    for (const int tick : where) if (Made m = make(tick); !m.path.isEmpty()) made.push_back(std::move(m));
    QGuiApplication::restoreOverrideCursor();
    if (made.empty()) { emit changed(); return false; }     // told in make()
    m_problem.clear();                                      // the first bar has none, the others do
    stop();
    int track = 0;
    {
        auto g = a.project().lock();
        Project& p = a.project();
        const TempoMap tempo = p.tempoMap();
        for (const Made& m : made) {
            // On the first track of transitions that is free there
            track = 0;
            for (const Track& t : p.tracks)
                if (t.kind == TrackKind::Audio && t.name.startsWith(kTrack) && std::none_of(p.clips.begin(), p.clips.end(), [&](const Clip& c) { return c.track == t.id && c.start < m.start + m.length && c.start + c.length > m.start; })) { track = t.id; break; }
            if (!track) {
                Track& t = p.addTrack(TrackKind::Audio, InstrumentType::Sampler, p.uniqueTrackName(kTrack));
                t.volume = 0.65f;
                track = t.id;
            }
            Clip c;
            c.id = p.newId();
            c.type = ClipType::Audio;
            c.track = track;
            c.start = m.start;
            c.length = m.length;
            c.audioPath = m.path;
            // It follows the tempo when it changes afterwards; over a change of tempo, it is right as it is
            c.tempoSync = tempo.steady(c.start, c.start + c.length);
            c.sourceBpm = tempo.bpmAt(c.start);
            p.clips.push_back(std::move(c));
        }
        ++p.structureVersion;
    }
    a.notifyChanged(true);
    a.commit(QStringLiteral("Add a transition"));
    emit a.statusMessage(made.size() > 1 ? QStringLiteral("%1 transitions were added, on the track “%2”.").arg(made.size()).arg(kTrack) : QStringLiteral("The transition is on the track “%1”.").arg(kTrack));
    emit changed();
    return true;
}

} // namespace halfstar
