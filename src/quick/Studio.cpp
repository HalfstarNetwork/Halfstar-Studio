#include "Studio.h"
#include "core/Playing.h"
#include "core/ClipEditing.h"
#include "vst/PluginGuard.h"
#include "core/Gestures.h"
#include "core/App.h"
#include "core/Extensions.h"
#include "core/Exchange.h"
#include "core/Section.h"
#include "core/ProjectStore.h"
#include "ui/Theme.h"
#include "ui/TrackActions.h"
#include "ui/widgets/Meter.h"

#include <QPushButton>
#include <QAccessible>
#include <QApplication>
#include <QWindow>
#include <QScreen>
#include <QGuiApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QInputDialog>
#include <QLocale>
#include <QMenu>
#include <QMessageBox>
#include <QSettings>
#include <QTimer>
#include <QUrl>
#include <algorithm>
#include <cmath>

namespace halfstar {

// ---------------------------------------------------------------------------
// Palette
// ---------------------------------------------------------------------------
Palette::Palette(QObject* parent) : QObject(parent) {
    connect(&Theme::instance(), &Theme::changed, this, &Palette::changed);
}
static const ThemeColors& tc() { return Theme::c(); }
bool Palette::dark() const { return tc().dark; }
QColor Palette::window() const { return tc().window; }
QColor Palette::panel() const { return tc().panel; }
QColor Palette::panelAlt() const { return tc().panelAlt; }
QColor Palette::raised() const { return tc().raised; }
QColor Palette::hover() const { return tc().hover; }
QColor Palette::field() const { return tc().field; }
QColor Palette::border() const { return tc().border; }
QColor Palette::borderStrong() const { return tc().dark ? tc().border.lighter(140) : tc().border.darker(112); }
QColor Palette::text() const { return tc().text; }
QColor Palette::textDim() const { return tc().textDim; }
QColor Palette::accent() const { return tc().accent; }
QColor Palette::accentSoft() const { QColor c = tc().accent; c.setAlpha(tc().dark ? 48 : 34); return c; }
QColor Palette::control() const { return tc().control; }
QColor Palette::controlHover() const { return tc().controlHover; }
QColor Palette::menu() const { return tc().menu; }
QColor Palette::selection() const { return tc().selection; }
QString Palette::fontFamily() const { return Theme::uiFont().family(); }
QString Palette::monoFamily() const { return Theme::monoFont().family(); }
qreal Palette::fontSize() const { return Theme::uiFont().pointSizeF(); }
QColor Palette::trackColor(int index) const { return Project::paletteColor(index); }

// ---------------------------------------------------------------------------
// Studio
// ---------------------------------------------------------------------------
static Studio* s_instance = nullptr;
Studio* Studio::instance() { return s_instance; }

static QWidget* dialogParent() { return nullptr; }

Studio::Studio(QObject* parent) : QObject(parent) {
    s_instance = this;
    auto& a = App::get();
    connect(&a, &App::titleChanged, this, &Studio::titleChanged);
    connect(&Gestures::instance(), &Gestures::writingChanged, this, &Studio::transportChanged);
    connect(&a, &App::projectChanged, this, &Studio::transportChanged);
    connect(&a, &App::projectChanged, this, &Studio::titleChanged);
    connect(&a, &App::historyChanged, this, &Studio::historyChanged);
    connect(&a, &App::statusMessage, this, [this](const QString& m) { setStatus(m, 8000); });
    connect(&a.engine(), &AudioEngine::transportChanged, this, &Studio::transportChanged);
    connect(&a.engine(), &AudioEngine::transportChanged, this, [this] { m_notes.follow(); });
    connect(&UiClock::instance(), &UiClock::tick, this, [this] { m_notes.follow(); });
    connect(&Playing::instance(), &Playing::changed, this, &Studio::transportChanged);
    // Another track is chosen before Play: it is the one to record
    connect(&a, &App::trackSelected, this, [this](int id) {
        auto& e = App::get().engine();
        if (!e.recordArmed() || e.isPlaying() || e.recordedTracks() > 1 || e.isRecordedOn(id)) return;
        const auto kind = [&] { auto g = App::get().project().lock(); const Track* t = App::get().project().track(id); return !t || id == MASTER_ID ? TrackKind::Bus : t->kind; }();
        if (kind != TrackKind::Bus) armFor(id);
    });
    connect(&a.engine(), &AudioEngine::recordingFinished, this, [this](int clip) {
        int takes = 1;
        QString from;
        {
            auto& p = App::get().project();
            auto g = p.lock();
            if (const Clip* c = p.clip(clip)) {
                takes = c->takes;
                if (const Track* t = p.track(c->track)) from = sourceName(p, *t);
            }
        }
        if (App::get().engine().heardNothing()) setStatus(QStringLiteral("The microphone gave only silence. See that it is not muted, or choose another one in Settings › Audio."), 0);
        else if (!from.isEmpty()) setStatus(QStringLiteral("Recorded from %1, which still plays too: mute one of the two.").arg(from), 0);
        else setStatus(takes > 1 ? QStringLiteral("%1 takes now: drag across the best of each, under the Arrangement.").arg(takes)
            : App::get().engine().recordedTracks() > 1 ? QStringLiteral("%1 tracks recorded.").arg(App::get().engine().recordedTracks()) : QStringLiteral("Recording added to the audio track."));
    });
    connect(&a.engine(), &AudioEngine::outputLost, this, [this](const QString& now) {
        setStatus(now.isEmpty() ? QStringLiteral("The sound card is gone. The sound comes back when there is one.") : QStringLiteral("The sound card is gone: playing on “%1”. Choose another one in Settings › Audio.").arg(now), 0);
        emit transportChanged();
    });
    connect(&a.engine(), &AudioEngine::outputBack, this, [this](const QString& name) { setStatus(QStringLiteral("Playing on “%1”.").arg(name)); });
    connect(&a.engine(), &AudioEngine::pluginsHeld, this, [this](const QStringList& names) {
        if (automation() || m_asking) return;
        m_asking = true;
        const QString all = names.join(QStringLiteral(", "));
        QMessageBox box(QMessageBox::Question, QStringLiteral("A plugin was left closed"),
                        QStringLiteral("Halfstar Studio stopped the last time that %1 was opened, so it was left closed.\n\nYour song is safe: its tracks and the settings of the plugin are kept, and it is only silent. If it needs a licence, open it once in its own application before you try again.").arg(all),
                        QMessageBox::NoButton, dialogParent());
        const auto* again = box.addButton(QStringLiteral("Try to open it"), QMessageBox::AcceptRole);
        box.setDefaultButton(box.addButton(QStringLiteral("Leave it closed"), QMessageBox::RejectRole));
        box.exec();
        m_asking = false;
        if (box.clickedButton() != again) return;
        guard::release();
        App::get().engine().retryPlugins();
        emit App::get().projectChanged();
    });
    connect(&a.engine(), &AudioEngine::recordingFailed, this, [this](const QString& why) { setStatus(QStringLiteral("The recording could not be written: %1").arg(why), 0); });
    connect(&App::get(), &App::pianoRollRequested, this, [this] { emit panelRequested(QStringLiteral("pianoroll")); });
    connect(&a, &App::controlRequested, this, [this] { emit panelRequested(QStringLiteral("control")); });
    connect(&a, &App::instrumentRequested, this, [this](int id) {
        auto& p = App::get().project();
        QString name;
        { auto g = p.lock(); if (const Track* t = p.track(id)) name = t->name; }
        emit instrumentRequested(id, name);
    });
    connect(&Theme::instance(), &Theme::changed, this, &Studio::appearanceChanged);
    connect(qGuiApp, &QGuiApplication::focusWindowChanged, this, &Studio::releaseKeys);
    // Position and master meter (~30 fps)
    connect(&UiClock::instance(), &UiClock::tick, this, [this] {
        auto& e = App::get().engine();
        for (int c = 0; c < 2; ++c) {
            const double v = e.trackPeak(MASTER_ID, c);
            m_level[c] = v > m_level[c] ? v : std::max(v, m_level[c] * 0.86);
        }
        if (auto& e = App::get().engine(); e.recordArmed()) {
            const double v = e.inputLevel();
            m_input = std::max(std::min(1.0, v), m_input * 0.86);
            m_inputClip = v > 0.985 ? 60 : std::max(0, m_inputClip - 1);
            if (e.monitorHowled()) {
                e.setMonitoring(false);
                emit transportChanged();
                setStatus(QStringLiteral("The microphone was hearing the speakers: use headphones to hear yourself."), 0);
            }
        } else m_input = m_inputClip = 0;
        if (e.punchOver()) e.stop();
        // Three times a second, or nobody can read it, and the window is drawn again for a number
        if (++m_beats % 20 == 0) m_cpu = int(std::lround(e.cpuLoad() * 100));
        emit tick();
        if (!App::get().project().tempos.empty() && std::abs(bpm() - m_shownBpm) > 0.04) { m_shownBpm = bpm(); emit transportChanged(); }
    });
    setStatus(a.engine().isRunning()
        ? QStringLiteral("Ready · Audio output: %1 · %2 Hz").arg(a.engine().deviceName()).arg(int(a.engine().sampleRate()))
        : QStringLiteral("No audio output found: playback is disabled, export still works."), 0);
}

void Studio::setStatus(const QString& s, int ms) {
    m_status = s;
    emit statusChanged();
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    // Read aloud by screen readers
    if (!s.isEmpty() && QAccessible::isActive() && qApp->focusWindow()) {
        QAccessibleAnnouncementEvent said(qApp->focusWindow(), s);
        QAccessible::updateAccessibility(&said);
    }
#endif
    if (ms > 0) {
        const QString shown = s;
        QTimer::singleShot(ms, this, [this, shown] { if (m_status == shown) { m_status.clear(); emit statusChanged(); } });
    }
}

QString Studio::version() const { return QStringLiteral(HALFSTAR_VERSION); }
QString Studio::channel() const { return QStringLiteral(HALFSTAR_CHANNEL); }
QString Studio::projectTitle() const {
    auto& p = App::get().project();
    auto g = p.lock();
    return p.title;
}
bool Studio::modified() const { return App::get().isModified(); }
bool Studio::playing() const { return App::get().engine().isPlaying(); }
bool Studio::looping() const { auto& p = App::get().project(); auto g = p.lock(); return p.looping; }
bool Studio::metronome() const { return App::get().engine().metronome(); }
QVariantMap Studio::click() const {
    const auto c = App::get().engine().click();
    return { { "sound", c.sound }, { "volume", c.volume }, { "halves", c.halves }, { "onlyRecording", c.onlyRecording }, { "countIn", c.countIn } };
}
void Studio::setClick(const QString& what, const QVariant& value) {
    QSettings s;
    if (what == QLatin1String("countIn")) {
        s.setValue("recording/countIn", value.toInt() > 0);
        if (value.toInt() > 0) s.setValue("recording/countInBars", value);
    } else s.setValue("metronome/" + what, value);
    App::get().engine().setClickFromSettings();
    emit transportChanged();
}
bool Studio::monitoring() const { return App::get().engine().monitoring(); }
void Studio::setMonitoring(bool on) {
    App::get().engine().setMonitoring(on);
    if (on) setStatus(QStringLiteral("You hear yourself, with the effects of the track. Wear headphones: speakers would howl."));
    emit transportChanged();
}
bool Studio::hasInput() const { return App::get().engine().hasInput(); }
QString Studio::monitorDelay() const { return QStringLiteral("%1 ms").arg(std::lround(App::get().engine().monitorDelayMs())); }
bool Studio::recordArmed() const { return App::get().engine().recordArmed(); }
bool Studio::punch() const { return QSettings().value("recording/punch", false).toBool(); }
void Studio::setPunch(bool on) {
    QSettings().setValue("recording/punch", on);
    setStatus(on ? QStringLiteral("Only the loop section will be recorded, in place of what the track has there.") : QStringLiteral("Recording begins where the song starts."));
    emit transportChanged();
}
int Studio::punchBars() const { return QSettings().value("recording/punchBars", 2).toInt(); }
void Studio::setPunchBars(int bars) { QSettings().setValue("recording/punchBars", bars); emit transportChanged(); }
bool Studio::writing() const { return Gestures::instance().writing(); }
void Studio::setWriting(bool on) { Gestures::instance().setWriting(on); }
// Where the playhead is: the tempo may change on the way
double Studio::bpm() const { auto& a = App::get(); auto g = a.project().lock(); return a.project().tempoAt(a.engine().positionTicks()); }
QString Studio::position() const {
    const double tick = App::get().engine().positionTicks();
    const int bar = int(tick) / barTicks() + 1;
    const int beat = int(tick) % barTicks() / halfstar::meter().pulseTicks() + 1;
    const int step = int(tick) % barTicks() % halfstar::meter().pulseTicks() / TICKS_PER_STEP + 1;
    return QStringLiteral("%1 . %2 . %3").arg(bar, 3, 10, QChar('0')).arg(beat).arg(step);
}
bool Studio::canUndo() const { return App::get().canUndo(); }
bool Studio::canRedo() const { return App::get().canRedo(); }
QString Studio::appearance() const { return Theme::instance().mode(); }
QString Studio::accent() const { return Theme::instance().accent(); }

// --- Transport ---
void Studio::togglePlay() { App::get().engine().togglePlay(); emit transportChanged(); }
void Studio::stop() {
    auto& a = App::get();
    auto& e = a.engine();
    if (!e.isPlaying()) {
        int start;
        { auto g = a.project().lock(); start = a.project().looping ? a.project().loopStart : 0; }
        e.setPosition(e.positionTicks() > start ? start : 0);
    }
    e.stop();
    emit transportChanged();
}
void Studio::setRecordArmed(bool on) {
    auto& a = App::get();
    if (on) { armFor(a.selectedTrack()); return; }
    // Tracks that were recorded together are again, when one of them is chosen
    if (a.engine().recordedTracks() > 0) m_recordedTogether = a.engine().recordTracks();
    a.engine().setRecordArmed(false, 0);
    emit transportChanged();
}

void Studio::recordVoice() { armFor(0); }

// An instrument: what is played on it. An audio track: its input. Anything else: the first audio track
void Studio::armFor(int id) {
    auto& a = App::get();
    int track = 0;
    QString instrument;
    {
        auto g = a.project().lock();
        const Track* t = id == MASTER_ID ? nullptr : a.project().track(id);
        if (t && t->kind == TrackKind::Audio) track = t->id;
        else if (t && t->isInstrument()) { track = t->id; instrument = t->name; }
        else for (auto& o : a.project().tracks) if (o.kind == TrackKind::Audio) { track = o.id; break; }
    }
    a.engine().setRecordArmed(true, track);
    if (std::find(m_recordedTogether.begin(), m_recordedTogether.end(), track) != m_recordedTogether.end())
        for (const int other : m_recordedTogether) if (other != track) a.engine().recordOn(other, true);
    setStatus(!instrument.isEmpty() ? QStringLiteral("Press Play: what you play on “%1” is written down. For your voice, select an audio track.").arg(instrument)
              : a.engine().canRecord() ? QStringLiteral("Recording armed: press Play to record on the audio track.") : QStringLiteral("No microphone found."));
    emit transportChanged();
}

bool Studio::recordsNotes() const { return App::get().engine().recordArmed() && App::get().engine().recordsNotes(); }
int Studio::noteGrid() const { return NoteRecorder::timing().grid; }
bool Studio::noteHalfway() const { return NoteRecorder::timing().halfway; }
void Studio::setNoteTiming(int grid, bool halfway) {
    NoteRecorder::setTiming({ grid, halfway });
    emit transportChanged();
}

void Studio::setLooping(bool on) {
    auto& a = App::get();
    { auto g = a.project().lock(); if (a.project().looping == on) return; a.project().looping = on; }
    emit a.projectChanged();
}
void Studio::goTo(const QString& where) {
    auto& a = App::get();
    const int at = int(std::lround(a.engine().positionTicks()));
    int to = 0;
    QString name;
    {
        auto g = a.project().lock();
        const Project& p = a.project();
        const int bar = p.meter.barTicks(), end = p.songLengthTicks();
        // The parts, or every fourth bar in a song that has none
        std::vector<int> stops { 0 };
        for (const Marker& m : p.markers) stops.push_back(m.tick);
        if (p.markers.empty()) for (int t = 4 * bar; t < end; t += 4 * bar) stops.push_back(t);
        stops.push_back(end);
        std::sort(stops.begin(), stops.end());
        if (where == QStringLiteral("end")) to = end;
        else if (where == QStringLiteral("next")) { const auto it = std::upper_bound(stops.begin(), stops.end(), at); to = it == stops.end() ? at : *it; }
        else if (where == QStringLiteral("previous")) {
            // Just after the beginning of a part, while it plays: the one before
            const int now = at - (a.engine().isPlaying() ? p.meter.beatTicks() : 1);
            for (const int t : stops) if (t <= now) to = t;
        }
        for (const Marker& m : p.markers) if (m.tick == to) name = m.name + QStringLiteral(", ");
        name += QStringLiteral("bar %1").arg(to / bar + 1);
    }
    a.engine().setPosition(to);
    emit transportChanged();
    setStatus(name.left(1).toUpper() + name.mid(1));
}

void Studio::loopSelection() {
    auto& a = App::get();
    int start;
    {
        auto g = a.project().lock();
        Project& p = a.project();
        const auto& ids = a.selectedClips();
        const auto [from, to] = ids.empty() ? std::pair(0, p.songLengthTicks()) : clips::range(p, ids);
        const int bar = p.meter.barTicks();
        start = p.loopStart = from / bar * bar;
        p.loopEnd = std::max(p.loopStart + bar, p.meter.roundUp(to));
        p.looping = true;
    }
    if (!a.engine().isPlaying()) a.engine().setPosition(start);
    emit a.projectChanged();
    emit transportChanged();
    a.commit(QStringLiteral("Loop section"));
}

void Studio::clearMutes() { halfstar::clearMutes(); }

void Studio::setMetronome(bool on) { App::get().engine().setMetronome(on); emit transportChanged(); }
void Studio::setBpm(double v) {
    auto& a = App::get();
    v = std::clamp(v, 40.0, 300.0);
    {
        auto g = a.project().lock();
        const int at = int(a.engine().positionTicks());
        if (std::abs(a.project().tempoAt(at) - v) < 1e-6) return;
        a.project().setTempo(at, v);
    }
    a.engine().syncRuntime();
    if (!a.project().tempos.empty()) emit a.projectChanged();       // the ruler shows it
    emit transportChanged();
}
QString Studio::meter() const { return halfstar::meter().name(); }
void Studio::setMeter(int beats, int unit) {
    auto& a = App::get();
    {
        auto g = a.project().lock();
        const TimeSignature m { beats, unit };
        if (!m.valid() || m == a.project().meter) return;
        section::setMeter(a.project(), m);
    }
    a.notifyChanged(false);
    emit a.notesChanged(0);
    emit transportChanged();
    a.commit(QStringLiteral("Time signature"));
    setStatus(QStringLiteral("The song counts in %1. The notes that are there stay where they are.").arg(meter()));
}
void Studio::commitBpm() { App::get().commit(QStringLiteral("Tempo"), true); }

int Studio::cpu() const { return m_cpu; }
bool Studio::countingIn() const { return App::get().engine().countingIn(); }

void Studio::tapTempo() {
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (!m_taps.isEmpty() && now - m_taps.last() > 2000) m_taps.clear(); // a new count
    m_taps << now;
    if (m_taps.size() > 8) m_taps.removeFirst();
    if (m_taps.size() < 3) { setStatus(QStringLiteral("Keep tapping in time…")); return; }
    const double ms = double(m_taps.last() - m_taps.first()) / double(m_taps.size() - 1);
    setBpm(std::round(60000.0 / ms));
    commitBpm();
    setStatus(QStringLiteral("Tempo: %1 BPM").arg(int(bpm())));
}

void Studio::capture() {
    auto& a = App::get();
    const int trackId = a.selectedTrack();
    std::vector<Note> notes = a.engine().capturedNotes(trackId);
    if (notes.empty()) {
        setStatus(QStringLiteral("Nothing to capture: play something on the selected instrument first (computer keyboard, piano keys or MIDI)."));
        return;
    }
    const auto timing = NoteRecorder::timing();
    int clipId = 0, bar = 0;
    {
        auto g = a.project().lock();
        Project& p = a.project();
        int end = 0;
        for (Note& n : notes) {
            n.start = std::max(0, timing.start(n.start));       // tidied up as a recording is, lengths as played
            end = std::max(end, n.start + TICKS_PER_STEP);
        }
        const int length = p.meter.roundUp(end);
        // on the loop section when the track is free there, otherwise after its last clip
        int start = p.loopStart, last = 0;
        bool taken = false;
        for (const auto& c : p.clips) {
            if (c.track != trackId || c.type != ClipType::Notes) continue;
            const Pattern* pat = p.pattern(c.patternId);
            last = std::max(last, c.start + c.length);
            taken |= pat && !pat->notes.empty() && c.start < start + length && c.start + c.length > start;
        }
        if (taken) start = p.meter.roundUp(last);
        else std::erase_if(p.clips, [&](const Clip& c) { return c.track == trackId && c.type == ClipType::Notes && c.start < start + length && c.start + c.length > start; });
        Clip& c = p.addNoteClip(trackId, start, length, length);
        for (Note& n : notes) n.length = std::min(n.length, length - n.start);
        p.pattern(c.patternId)->notes = notes;
        clipId = c.id;
        bar = start / p.meter.barTicks() + 1;
    }
    a.notifyChanged(false);
    emit a.notesChanged(0);
    a.commit(QStringLiteral("Capture"));
    setStatus(QStringLiteral("Captured %1 notes into a clip at bar %2.").arg(notes.size()).arg(bar));
    a.openPianoRoll(clipId);
}

void Studio::addTrack() {
    QMenu m;
    fillAddTrackMenu(&m);
    m.exec(QCursor::pos());
}
void Studio::groupTrack() { if (const int id = App::get().selectedTrack(); id != MASTER_ID) halfstar::groupTrack(id); }
void Studio::renameTrack() { halfstar::renameTrack(App::get().selectedTrack()); }
QStringList Studio::history() const { return App::get().history(); }
int Studio::historyIndex() const { return App::get().historyIndex(); }
void Studio::goToHistory(int index) { App::get().goTo(index); }
void Studio::undo() { App::get().undo(); }
void Studio::redo() { App::get().redo(); }

// --- Projects ---
static QString relativeTime(const QDateTime& t) {
    const qint64 s = t.secsTo(QDateTime::currentDateTime());
    if (s < 60) return QStringLiteral("just now");
    if (s < 3600) return QStringLiteral("%1 min ago").arg(s / 60);
    if (s < 86400) return QStringLiteral("%1 h ago").arg(s / 3600);
    if (s < 7 * 86400) return QStringLiteral("%1 d ago").arg(s / 86400);
    return QLocale().toString(t.date(), QLocale::ShortFormat);
}

static QVariantMap projectEntry(const ProjectInfo& info) {
    QString meta = QStringLiteral("%1 BPM").arg(info.bpm, 0, 'f', info.bpm == int(info.bpm) ? 0 : 1);
    if (!info.keyLabel().isEmpty()) meta += QStringLiteral(" · ") + info.keyLabel();
    QString initials;
    for (const QString& w : info.title.split(' ', Qt::SkipEmptyParts)) { initials += w.at(0).toUpper(); if (initials.size() == 2) break; }
    return { { "path", info.path },
             { "title", info.title },
             { "meta", meta },
             { "folder", QDir::toNativeSeparators(QFileInfo(info.path).absolutePath()) },
             { "when", relativeTime(info.modified) },
             { "modified", info.modified },
             { "tags", info.tags },
             { "notes", info.notes },
             { "bpm", info.bpm },
             { "autosave", info.hasAutosave },
             { "pinned", ProjectStore::pinned().contains(info.path) },
             { "open", !App::get().projectPath().isEmpty() && QFileInfo(info.path) == QFileInfo(App::get().projectPath()) },
             { "initials", initials.isEmpty() ? QStringLiteral("?") : initials },
             { "color", Project::paletteColor(int(qHash(info.path) % 12)) } };
}

QVariantList Studio::projects() const {
    QVariantList out;
    for (const auto& info : ProjectStore::listProjects()) out << projectEntry(info);
    return out;
}

QVariantList Studio::recentProjects(int count) const {
    QVariantList out;
    for (const auto& info : ProjectStore::listProjects()) {
        if (out.size() >= count) break;
        out << projectEntry(info);
    }
    return out;
}

QVariantList Studio::templates() const {
    QVariantList out;
    for (const auto& t : Extensions::get().templates)
        out << QVariantMap{ { "id", t.id }, { "name", t.name }, { "genre", t.genre }, { "category", t.category },
                            { "description", t.description }, { "bpm", t.bpm } };
    out << QVariantMap{ { "id", QString() }, { "name", QStringLiteral("Empty") }, { "genre", QString() },
                        { "category", QStringLiteral("Start") }, { "description", QStringLiteral("Just the mixer, no tracks") },
                        { "bpm", 120 } };
    return out;
}

QVariantList Studio::quickTemplates(int count) const {
    const QVariantList all = templates();
    const QStringList used = QSettings().value("project/usedTemplates").toStringList();
    QVariantList out;
    const auto add = [&](const QVariant& t) { if (out.size() < count && !out.contains(t)) out << t; };
    for (const auto& t : all) if (t.toMap()["id"].toString().isEmpty()) add(t);
    for (const QString& id : used) for (const auto& t : all) if (t.toMap()["id"].toString() == id) add(t);
    for (const auto& t : all) add(t);
    return out;
}

QStringList Studio::templateCategories() const {
    QStringList c = { QStringLiteral("All") };
    for (const auto& t : Extensions::get().templates) if (!c.contains(t.category)) c << t.category;
    if (!c.contains(QStringLiteral("Start"))) c << QStringLiteral("Start");
    return c;
}

bool Studio::createProject(const QString& name, const QString& templateId) {
    if (!maybeSave()) return false;
    QString err;
    const QString path = ProjectStore::createProject(name.trimmed().isEmpty() ? QStringLiteral("New project") : name.trimmed(),
                                                     templateId, &err);
    if (path.isEmpty()) { QMessageBox::warning(dialogParent(), QStringLiteral("New project"), err); return false; }
    if (!templateId.isEmpty()) {
        QStringList used = QSettings().value("project/usedTemplates").toStringList();
        used.removeAll(templateId);
        used.prepend(templateId);
        QSettings().setValue("project/usedTemplates", used.mid(0, 8));
    }
    return openFile(path);
}

bool Studio::openProject(const QString& path) {
    if (path == App::get().projectPath()) { emit projectOpened(); return true; }
    if (!maybeSave()) return false;
    if (const auto* format = exchange::formatOf(path)) { exchange::openWith(format->id, path); emit projectOpened(); return true; }
    return openFile(path);
}

bool Studio::openFile(const QString& path) {
    QString err;
    QString source = path;
    const QFileInfo autosave(ProjectStore::autosavePath(path));
    if (autosave.exists() && autosave.lastModified() > QFileInfo(path).lastModified()) {
        auto r = QMessageBox::question(dialogParent(), QStringLiteral("Recover unsaved changes?"),
            QStringLiteral("An autosave from %1 is newer than the last save of this project.\n\nOpen the autosaved version?")
                .arg(QLocale().toString(autosave.lastModified(), QLocale::ShortFormat)),
            QMessageBox::Yes | QMessageBox::No);
        if (r == QMessageBox::Yes) source = autosave.absoluteFilePath();
    }
    if (!App::get().openProject(path, &err, source)) {
        QMessageBox::warning(dialogParent(), QStringLiteral("Open"), QStringLiteral("Could not open the project:\n%1").arg(err));
        return false;
    }
    QSettings().setValue("project/last", path);
    setStatus(QStringLiteral("Opened %1").arg(QFileInfo(path).fileName()));
    emit projectOpened();
    return true;
}

void Studio::openFileDialog() {
    QStringList filters { QStringLiteral("Halfstar Studio projects (*.hstudio)") };
    for (const auto& format : Extensions::get().projectFormats) filters << format.filter;
    const QString f = QFileDialog::getOpenFileName(dialogParent(), QStringLiteral("Open project"), App::projectsDir(), filters.join(QStringLiteral(";;")));
    if (!f.isEmpty()) openProject(f);
}

bool Studio::save() {
    auto& a = App::get();
    if (a.projectPath().isEmpty()) return saveAs();
    QString err;
    if (!a.saveProject(a.projectPath(), &err)) { QMessageBox::warning(dialogParent(), QStringLiteral("Save"), err); return false; }
    setStatus(QStringLiteral("Saved to %1").arg(QDir::toNativeSeparators(QFileInfo(a.projectPath()).absolutePath())));
    return true;
}

bool Studio::saveAs() {
    auto& a = App::get();
    const bool untitled = a.projectPath().isEmpty();
    QString title;
    { auto g = a.project().lock(); title = a.project().title; }
    bool ok = false;
    const QString name = QInputDialog::getText(dialogParent(), untitled ? QStringLiteral("Save project") : QStringLiteral("Save as new project"),
                                               QStringLiteral("Project name:"), QLineEdit::Normal,
                                               untitled ? title : title + QStringLiteral(" copy"), &ok);
    if (!ok || name.trimmed().isEmpty()) return false;
    QString err;
    if (!a.saveAsNew(name, &err)) { QMessageBox::warning(dialogParent(), QStringLiteral("Save"), err); return false; }
    setStatus(QStringLiteral("Saved to %1").arg(QDir::toNativeSeparators(QFileInfo(a.projectPath()).absolutePath())));
    return true;
}

bool Studio::maybeSave() {
    if (!App::get().isModified()) return true;
    auto r = QMessageBox::question(dialogParent(), QStringLiteral("Halfstar Studio"),
                                   QStringLiteral("The project has unsaved changes. Save before continuing?"),
                                   QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
    if (r == QMessageBox::Cancel) return false;
    if (r == QMessageBox::Save) return save();
    return true;
}

void Studio::renameProject(const QString& path) {
    ProjectInfo info;
    ProjectStore::readInfo(path, info);
    bool ok = false;
    const QString name = QInputDialog::getText(dialogParent(), QStringLiteral("Rename"), QStringLiteral("New name:"),
                                               QLineEdit::Normal, info.title, &ok);
    if (!ok || name.trimmed().isEmpty()) return;
    QString err, newPath;
    App::get().waitForAutosave();
    if (!ProjectStore::renameProject(path, name.trimmed(), &newPath, &err)) QMessageBox::warning(dialogParent(), QStringLiteral("Rename"), err);
    else App::get().projectMoved(path, newPath);
    emit homeRequested();
}
void Studio::pinProject(const QString& path, bool on) { ProjectStore::setPinned(path, on); emit homeRequested(); }
void Studio::duplicateProject(const QString& path) {
    QString err;
    App::get().waitForAutosave();
    if (ProjectStore::duplicateProject(path, &err).isEmpty()) QMessageBox::warning(dialogParent(), QStringLiteral("Duplicate"), err);
    emit homeRequested();
}
void Studio::trashProject(const QString& path) {
    ProjectInfo info;
    ProjectStore::readInfo(path, info);
    if (QMessageBox::question(dialogParent(), QStringLiteral("Move to Recycle Bin"),
                              QStringLiteral("Move “%1” to the Recycle Bin?").arg(info.title)) != QMessageBox::Yes) return;
    QString err;
    App::get().waitForAutosave();
    if (!ProjectStore::trashProject(path, &err)) QMessageBox::warning(dialogParent(), QStringLiteral("Move to Recycle Bin"), err);
    else if (path == App::get().projectPath()) App::get().newProject();     // or the next save would bring half of it back
    emit homeRequested();
}
void Studio::editProjectInfo(const QString& path) { emit projectInfoRequested(path); }

QVariantMap Studio::projectInfo(const QString& path) const {
    auto& a = App::get();
    QVariantMap m;
    if (path.isEmpty()) {
        auto g = a.project().lock();
        const auto& p = a.project();
        m = { { "title", p.title }, { "notes", p.notes }, { "tags", p.tags.join(QStringLiteral(", ")) },
              { "bpm", p.bpm }, { "root", p.scaleRoot }, { "scale", int(p.scale) } };
    } else {
        ProjectInfo info;
        ProjectStore::readInfo(path, info);
        m = { { "title", info.title }, { "notes", info.notes }, { "tags", info.tags.join(QStringLiteral(", ")) },
              { "bpm", info.bpm }, { "root", info.scaleRoot }, { "scale", int(info.scale) } };
    }
    QStringList roots, scales;
    for (int k = 0; k < 12; ++k) roots << noteName(k).chopped(1);
    for (int sc = 0; sc < int(ScaleType::Count); ++sc) scales << scaleName(ScaleType(sc));
    m.insert("rootNames", roots);
    m.insert("scaleNames", scales);
    return m;
}

QString Studio::saveProjectInfo(const QString& path, const QString& title, const QString& tagsText, const QString& notes,
                                double bpm, int root, int scale) {
    QStringList tags;
    for (const QString& t : tagsText.split(',', Qt::SkipEmptyParts)) tags << t.trimmed();
    bpm = std::clamp(bpm, 40.0, 300.0);
    auto& a = App::get();
    if (path.isEmpty()) {
        {
            auto g = a.project().lock();
            if (!title.trimmed().isEmpty()) a.project().title = title.trimmed();
            a.project().tags = tags;
            a.project().notes = notes;
            a.project().bpm = bpm;
            a.project().scaleRoot = root;
            a.project().scale = ScaleType(scale);
        }
        a.notifyChanged(true);
        a.commit(QStringLiteral("Project info"));
        emit a.titleChanged();
    } else {
        QString err, now;
        a.waitForAutosave();
        if (!ProjectStore::updateInfo(path, title, tags, notes, bpm, root, ScaleType(scale), &err, &now)) return err;
        if (path == a.projectPath()) {
            // It is open: the same changes here, or the next save would take them back
            {
                auto g = a.project().lock();
                a.project().tags = tags;
                a.project().notes = notes;
                a.project().bpm = bpm;
                a.project().scaleRoot = root;
                a.project().scale = ScaleType(scale);
            }
            a.projectMoved(path, now);
            a.notifyChanged(true);
            a.commit(QStringLiteral("Project info"));
        }
    }
    emit titleChanged();
    return {};
}

void Studio::showVersions() { emit dialogRequested(QStringLiteral("versions")); }

QVariantList Studio::versions() const {
    QVariantList out;
    const QString path = App::get().projectPath();
    if (path.isEmpty()) return out;
    for (const VersionInfo& v : ProjectStore::versions(path))
        out << QVariantMap { { "label", QLocale().toString(v.when, QStringLiteral("dddd d MMMM yyyy · HH:mm")) }, { "path", v.path } };
    return out;
}

bool Studio::hasProjectFile() const { return !App::get().projectPath().isEmpty(); }

void Studio::restoreVersion(const QString& version) {
    if (!maybeSave()) return;
    QString err;
    const QString path = App::get().projectPath();
    if (!App::get().openProject(path, &err, version)) QMessageBox::warning(dialogParent(), QStringLiteral("Versions"), err);
    else setStatus(QStringLiteral("Version restored. Save to keep it."));
}
void Studio::showProjectFolder(const QString& path) {
    const QString p = path.isEmpty() ? App::get().projectPath() : path;
    QDesktopServices::openUrl(QUrl::fromLocalFile(p.isEmpty() ? App::projectsDir() : QFileInfo(p).absolutePath()));
}
void Studio::showProjectsFolder() { QDesktopServices::openUrl(QUrl::fromLocalFile(App::projectsDir())); }

// --- Dialogs (Qt Widgets for now) ---
void Studio::showExport() { emit dialogRequested(QStringLiteral("export")); }
void Studio::showSettings() { emit dialogRequested(QStringLiteral("settings")); }
void Studio::showPlugins() { emit dialogRequested(QStringLiteral("plugins")); }
void Studio::showGettingStarted() { emit dialogRequested(QStringLiteral("gettingStarted")); }
void Studio::showAbout() { emit dialogRequested(QStringLiteral("about")); }
void Studio::openUrl(const QString& url) { QDesktopServices::openUrl(QUrl(url)); }
void Studio::setAppearance(const QString& mode) {
    Theme::instance().apply(mode);
    // kept here, not in apply(): --appearance is for one run
    QSettings().setValue(QStringLiteral("ui/appearance"), mode);
}
QStringList Studio::appearances() const { return Theme::instance().modes(); }

bool Studio::automation() const { return qApp->property("automation").toBool(); }

void Studio::minimizeWindow(QWindow* w) {
    if (!w) return;
    // keep Maximized in the state so restoring from the taskbar gives the same size and place
    w->setWindowStates((w->windowStates() & Qt::WindowMaximized) | Qt::WindowMinimized);
}

void Studio::toggleMaximized(QWindow* w) {
    if (!w) return;
    if (w->windowStates() & Qt::WindowMaximized) w->showNormal();
    else w->showMaximized();
}

void Studio::restoreWindowGeometry(QWindow* w) {
    if (!w || qApp->property("automation").toBool()) return;   // screenshots keep the default size
    QSettings s;
    const QRect r = s.value("window/geometry").toRect();
    if (r.isValid()) {
        // only if it is still visible on one of the screens (a screen may have been unplugged)
        for (QScreen* sc : QGuiApplication::screens()) {
            const QRect avail = sc->availableGeometry();
            if (avail.intersected(r).width() >= 200 && avail.intersected(r).height() >= 150) {
                w->setGeometry(r.intersected(sc->availableGeometry().adjusted(-2000, 0, 2000, 2000)));
                break;
            }
        }
    } else if (QScreen* sc = w->screen()) {
        // first launch: centred, 85 % of the screen
        const QRect a = sc->availableGeometry();
        const QSize sz(std::min(1500, int(a.width() * 0.85)), std::min(920, int(a.height() * 0.85)));
        w->setGeometry(QRect(a.center() - QPoint(sz.width() / 2, sz.height() / 2), sz));
    }
}

void Studio::saveWindowGeometry(QWindow* w, const QRect& normal) {
    if (!w || qApp->property("automation").toBool()) return;
    QSettings s;
    if (normal.isValid()) s.setValue("window/geometry", normal);
    s.setValue("window/maximized", bool(w->windowStates() & Qt::WindowMaximized));
}

bool Studio::requestQuit() {
    if (!maybeSave()) return false;
    App::get().engine().stop();
    return true;
}

QVariantList Studio::instrumentTracks() const {
    QVariantList out;
    auto& p = App::get().project();
    auto g = p.lock();
    for (auto& t : p.tracks)
        if (t.isInstrument()) out << QVariantMap{ { "id", t.id }, { "name", t.name } };
    return out;
}
void Studio::openInstrument(int trackId) { App::get().openInstrument(trackId); }

// ---------------------------------------------------------------------------
// Computer-keyboard piano. On Windows the physical key position (scan code) is
// used, so it works the same on QWERTY, AZERTY and QWERTZ layouts:
//   bottom row  Z X C V B N M ,   white keys from C   (S D G H J = black keys)
//   top row     Q W E R T Y U I O P   one octave higher
// ---------------------------------------------------------------------------
static int scanCodeToSemitone(quint32 sc) {
    switch (sc) {
    case 0x2C: return 0;  case 0x1F: return 1;  case 0x2D: return 2;  case 0x20: return 3;
    case 0x2E: return 4;  case 0x2F: return 5;  case 0x22: return 6;  case 0x30: return 7;
    case 0x23: return 8;  case 0x31: return 9;  case 0x24: return 10; case 0x32: return 11;
    case 0x33: return 12;
    case 0x10: return 12; case 0x03: return 13; case 0x11: return 14; case 0x04: return 15;
    case 0x12: return 16; case 0x13: return 17; case 0x06: return 18; case 0x14: return 19;
    case 0x07: return 20; case 0x15: return 21; case 0x08: return 22; case 0x16: return 23;
    case 0x17: return 24; case 0x18: return 26; case 0x19: return 28;
    default: return -1;
    }
}
static int keyToSemitone(int key) {
    switch (key) {
    case Qt::Key_Z: return 0;  case Qt::Key_S: return 1;  case Qt::Key_X: return 2;  case Qt::Key_D: return 3;
    case Qt::Key_C: return 4;  case Qt::Key_V: return 5;  case Qt::Key_G: return 6;  case Qt::Key_B: return 7;
    case Qt::Key_H: return 8;  case Qt::Key_N: return 9;  case Qt::Key_J: return 10; case Qt::Key_M: return 11;
    case Qt::Key_Q: return 12; case Qt::Key_W: return 14; case Qt::Key_E: return 16; case Qt::Key_R: return 17;
    case Qt::Key_T: return 19; case Qt::Key_Y: return 21; case Qt::Key_U: return 23; case Qt::Key_I: return 24;
    case Qt::Key_O: return 26; case Qt::Key_P: return 28;
    default: return -1;
    }
}

bool Studio::pianoKey(int key, quint32 nativeScanCode, bool pressed, bool autoRepeat) {
#ifdef _WIN32
    const int semi = scanCodeToSemitone(nativeScanCode);
    Q_UNUSED(key);
#else
    Q_UNUSED(nativeScanCode);
    const int semi = keyToSemitone(key);
#endif
    if (semi < 0) return false;
    if (autoRepeat) return true;
    auto& a = App::get();
    if (!pressed) {
        // the note it started, whatever track is selected now
        if (const auto held = m_heldKeys.constFind(semi); held != m_heldKeys.constEnd()) {
            const auto note = *held;
            m_heldKeys.erase(held);
            // Two letters can play the same note of the scale: it goes on until both are up
            if (std::none_of(m_heldKeys.cbegin(), m_heldKeys.cend(), [&](const auto& other) { return other == note; })) a.engine().liveNote(note.first, note.second, 0.f, false);
        }
        return true;
    }
    if (m_heldKeys.contains(semi)) return true;
    const int track = a.selectedTrack();
    int base;
    { auto g = a.project().lock(); base = (defaultKey(track) / 12) * 12; }
    const auto& hand = Playing::instance();
    const int note = hand.key(std::clamp(base + 12 * hand.octave() + semi, 0, 127));
    m_heldKeys.insert(semi, { track, note });
    a.engine().liveNote(track, note, 0.85f, true, true);
    return true;
}

int Studio::keyOctave() const { return Playing::instance().octave(); }
bool Studio::playInScale() const { return Playing::instance().inScale(); }

void Studio::shiftKeys(int octaves) {
    auto& hand = Playing::instance();
    hand.setOctave(hand.octave() + octaves);
    const int o = hand.octave();
    setStatus(o == 0 ? QStringLiteral("The letters of your keyboard play the usual octave.")
                     : QStringLiteral("The letters of your keyboard play %1 octave%2 %3.").arg(std::abs(o)).arg(std::abs(o) == 1 ? "" : "s", o > 0 ? QStringLiteral("higher") : QStringLiteral("lower")));
}

void Studio::setPlayInScale(bool on) {
    Playing::instance().setInScale(on);
    QString scale;
    { auto& p = App::get().project(); auto g = p.lock(); if (p.scale != ScaleType::None) scale = scaleName(p.scale); }
    setStatus(!on ? QStringLiteral("Every key plays its own note.")
              : scale.isEmpty() ? QStringLiteral("The song has no scale yet: choose one in the Piano roll, and no key will play a wrong note.")
                                : QStringLiteral("What you play stays in the scale of the song: a wrong note goes to the closest one."));
}

int Studio::noteRepeat() const { return Playing::instance().repeat(); }

void Studio::setNoteRepeat(int ticks) {
    Playing::instance().setRepeat(ticks);
    setStatus(ticks > 0 ? QStringLiteral("Hold a pad or a key: it plays again and again, in time with the song.") : QStringLiteral("A pad or a key plays once."));
}

void Studio::leaveEditor() {
    releaseKeys();
    if (App::get().engine().isPlaying()) App::get().engine().stop();
}

// Another window took the keyboard: the keys that are down will never be seen going up
void Studio::releaseKeys() {
    for (const auto& [track, note] : std::as_const(m_heldKeys)) App::get().engine().liveNote(track, note, 0.f, false);
    m_heldKeys.clear();
}

} // namespace halfstar
