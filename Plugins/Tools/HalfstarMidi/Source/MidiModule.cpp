// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar MIDI — MIDI keyboards (live play and recording) and .mid import/export.
#include "MachineOut.h"
#include "MidiClock.h"
#include "MidiFile.h"
#include "MidiInput.h"
#include "core/App.h"
#include "core/Arranging.h"
#include "core/Section.h"
#include "core/Extensions.h"
#include "core/Playing.h"

#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>
#include <QSettings>
#include <algorithm>
#include <array>

namespace halfstar {

static constexpr std::array kBends { 2, 1, 3, 5, 7, 12 };
static QStringList bendNames() {
    return { QStringLiteral("2 semitones"), QStringLiteral("1 semitone"), QStringLiteral("3 semitones"), QStringLiteral("5 semitones"),
             QStringLiteral("7 semitones"), QStringLiteral("One octave") };
}

static QStringList touchNames() {
    return { QStringLiteral("Normal"), QStringLiteral("Light: soft playing is louder"), QStringLiteral("Heavy: softer, harder to play loud"), QStringLiteral("Always the same strength") };
}

static QStringList delayNames() {
    QStringList l { QStringLiteral("No") };
    for (const int ms : { 5, 10, 15, 20, 30, 40, 50, 75, 100, 150, 200 }) l << QStringLiteral("%1 ms").arg(ms);
    return l;
}

static void startMidiInput() {
    auto& midi = MidiInput::instance();
    const QString saved = QSettings().value("midi/input").toString();
    if (QSettings().value("midi/enabled", true).toBool()) {
        if (!midi.open(saved) && !saved.isEmpty()) midi.open(QString());
    }
    auto& clock = MidiClock::instance();
    if (const QString machine = QSettings().value("midi/clock").toString(); !machine.isEmpty()) clock.open(machine);
    SettingsPageSpec page;
    page.name = QStringLiteral("MIDI");
    page.subtitle = QStringLiteral("Play and record with a MIDI keyboard, and keep machines in time with the song.");
    page.fields = [] {
        auto& midi = MidiInput::instance();
        QStringList ports { QStringLiteral("None") };
        ports << midi.ports();
        const QString cur = midi.currentPort().isEmpty() ? QStringLiteral("None") : midi.currentPort();
        auto& clock = MidiClock::instance();
        // One that is not plugged in keeps its place in the list
        const QString machine = QSettings().value("midi/clock").toString();
        QStringList machines { QStringLiteral("None") };
        machines << clock.ports();
        if (!machine.isEmpty() && !machines.contains(machine)) machines << machine;
        const QStringList delays = delayNames();
        return QVariantList {
            QVariantMap { { "id", "port" }, { "kind", "choice" }, { "label", QStringLiteral("MIDI keyboard") },
                          { "options", ports }, { "value", cur } },
            QVariantMap { { "id", "record" }, { "kind", "check" }, { "label", QStringLiteral("Record what I play every time the song plays, without the Record button") },
                          { "value", midi.recording() } },
            QVariantMap { { "id", "touch" }, { "kind", "choice" }, { "label", QStringLiteral("Touch of the keys") },
                          { "options", touchNames() }, { "value", touchNames().value(Playing::instance().touch()) } },
            QVariantMap { { "id", "scale" }, { "kind", "check" }, { "label", QStringLiteral("Only notes of the scale: a wrong key plays the closest one") },
                          { "value", Playing::instance().inScale() } },
            QVariantMap { { "id", "bend" }, { "kind", "choice" }, { "label", QStringLiteral("Pitch wheel") },
                          { "options", bendNames() }, { "value", bendNames().value(int(std::find(kBends.begin(), kBends.end(), midi.bendRange()) - kBends.begin())) } },
            QVariantMap { { "id", "clock" }, { "kind", "choice" }, { "label", QStringLiteral("Send the MIDI clock to") },
                          { "options", machines }, { "value", machine.isEmpty() ? QStringLiteral("None") : machine } },
            QVariantMap { { "id", "clockDelay" }, { "kind", "choice" }, { "label", QStringLiteral("The machine is early: wait") },
                          { "options", delays }, { "value", clock.delay() ? QStringLiteral("%1 ms").arg(clock.delay()) : delays.first() } },
            QVariantMap { { "id", "clockTip" }, { "kind", "hint" },
                          { "label", QStringLiteral("A drum machine or a synth then starts, stops and keeps the tempo with the song. Choose “external clock” or “MIDI sync” on the machine.") } },
            QVariantMap { { "id", "tip" }, { "kind", "hint" },
                          { "label", midi.ports().isEmpty()
                                ? QStringLiteral("No MIDI keyboard detected. Plug it in, then reopen Settings.")
                                : QStringLiteral("The keyboard plays the selected instrument. Press Record, then Play, to write what you play. Right-click Record to choose how the timing is tidied up.") } },
        };
    };
    page.set = [](const QString& id, const QVariant& v) {
        auto& midi = MidiInput::instance();
        if (id == QStringLiteral("port")) {
            const QString name = v.toString();
            if (name == QStringLiteral("None")) { midi.close(); QSettings().setValue("midi/enabled", false); return; }
            QSettings().setValue("midi/enabled", true);
            midi.open(name);
        } else if (id == QStringLiteral("clock")) {
            auto& clock = MidiClock::instance();
            const QString name = v.toString() == QStringLiteral("None") ? QString() : v.toString();
            QSettings().setValue("midi/clock", name);
            clock.close();
            if (!name.isEmpty()) emit App::get().statusMessage(clock.open(name) ? QStringLiteral("%1 follows the song").arg(name) : QStringLiteral("%1 could not be opened. Is it plugged in, or used by another application?").arg(name));
        } else if (id == QStringLiteral("clockDelay")) {
            MidiClock::instance().setDelay(v.toString().section(QLatin1Char(' '), 0, 0).toInt());
        } else if (id == QStringLiteral("bend")) {
            QSettings().setValue("midi/bendRange", kBends[size_t(std::max(0, int(bendNames().indexOf(v.toString()))))]);
        } else if (id == QStringLiteral("touch")) {
            Playing::instance().setTouch(std::max(0, int(touchNames().indexOf(v.toString()))));
        } else if (id == QStringLiteral("scale")) {
            Playing::instance().setInScale(v.toBool());
        } else if (id == QStringLiteral("record")) {
            midi.setRecording(v.toBool());
        }
    };
    Extensions::get().settingsPages.push_back(page);
    QObject::connect(&midi, &MidiInput::portChanged, &App::get(), [](const QString& name) {
        if (!name.isEmpty()) emit App::get().statusMessage(QStringLiteral("MIDI keyboard connected: %1").arg(name));
    });
}

// A whole song: one track per MIDI track, on the arrangement
static void importSong() {
    const QString title = QStringLiteral("Import a MIDI song");
    const QString path = QFileDialog::getOpenFileName(nullptr, title, {}, QStringLiteral("MIDI files (*.mid *.midi)"));
    if (path.isEmpty()) return;
    std::vector<midi::Track> tracks;
    midi::Time time;
    QString error;
    if (!midi::read(path, tracks, &time, &error)) { QMessageBox::warning(nullptr, title, error); return; }
    std::erase_if(tracks, [](const midi::Track& t) { return t.notes.empty(); });
    if (tracks.empty()) { QMessageBox::information(nullptr, title, QStringLiteral("This file contains no notes.")); return; }
    auto& a = App::get();
    {
        auto g = a.project().lock();
        Project& p = a.project();
        // An empty project takes the time signature and the tempos of the file
        if (p.clips.empty()) {
            if (time.meter.valid()) section::setMeter(p, time.meter);
            if (time.bpm > 0) { p.bpm = std::clamp(time.bpm, MIN_BPM, MAX_BPM); p.tempos = time.tempos; }
        }
        for (const auto& t : tracks) {
            const QString name = t.name.trimmed().isEmpty() ? QFileInfo(path).completeBaseName() : t.name.trimmed();
            Track& track = p.addTrack(TrackKind::Instrument, InstrumentType::Synth, name.left(24));
            track.params = defaultValues(instrumentParams(InstrumentType::Synth));
            int end = barTicks();
            for (const Note& n : t.notes) end = std::max(end, n.start + n.length);
            end = meter().roundUp(end);
            const int pattern = p.addNoteClip(track.id, 0, end).patternId;
            p.pattern(pattern)->notes = t.notes;
        }
        ++p.structureVersion;
    }
    a.notifyChanged(true);
    a.commit(title);
    emit a.statusMessage(QStringLiteral("%1 tracks added from %2").arg(tracks.size()).arg(QFileInfo(path).fileName()));
}

// The song as it is played: one MIDI track per instrument
static void exportSong() {
    const QString title = QStringLiteral("Export the song as MIDI");
    auto& a = App::get();
    std::vector<midi::Track> tracks;
    midi::Time time;
    QString name;
    {
        auto g = a.project().lock();
        const Project& p = a.project();
        name = p.title;
        time = { p.bpm, p.tempos, p.meter };
        for (const Track& t : p.tracks)
            if (auto notes = arranging::songNotes(p, t.id); !notes.empty()) tracks.push_back({ t.name, std::move(notes) });
    }
    if (tracks.empty()) { QMessageBox::information(nullptr, title, QStringLiteral("There are no notes in the Arrangement yet.")); return; }
    const QString path = QFileDialog::getSaveFileName(nullptr, title, name + QStringLiteral(".mid"), QStringLiteral("MIDI files (*.mid)"));
    if (path.isEmpty()) return;
    QString error;
    if (!midi::write(path, tracks, time, &error)) QMessageBox::warning(nullptr, title, error);
    else emit a.statusMessage(QStringLiteral("%1 tracks saved in %2").arg(tracks.size()).arg(QFileInfo(path).fileName()));
}

class MidiModule : public Module {
public:
    void startup() override {
        Extensions::get().actions.push_back({ QStringLiteral("HalfstarMidi"), QStringLiteral("Import a MIDI song…"), QStringLiteral("midi"), QStringLiteral("arrangement"),
                                              QStringLiteral("Import a MIDI song: one track per instrument"), importSong });
        Extensions::get().actions.push_back({ QStringLiteral("HalfstarMidi"), QStringLiteral("Export the song as MIDI…"), QStringLiteral("save"), {},
                                              QStringLiteral("Export the song as MIDI: the notes of every instrument, for other music software"), exportSong });
        NoteFileFormat f;
        f.name = QStringLiteral("MIDI file");
        f.filter = QStringLiteral("MIDI files (*.mid *.midi)");
        f.extension = QStringLiteral("mid");
        f.read = [](const QString& path, std::vector<NoteTrack>& out, double* bpm, QString* err) {
            std::vector<midi::Track> tracks;
            midi::Time time;
            if (!midi::read(path, tracks, &time, err)) return false;
            if (bpm && time.bpm > 0) *bpm = time.bpm;
            for (auto& t : tracks) out.push_back({ t.name, t.notes });
            return true;
        };
        f.write = [](const QString& path, const std::vector<NoteTrack>& in, double bpm, QString* err) {
            std::vector<midi::Track> tracks;
            for (auto& t : in) tracks.push_back({ t.name, t.notes });
            return midi::write(path, tracks, { bpm, {}, meter() }, err);
        };
        Extensions::get().noteFormats.push_back(f);
        startMidiInput();
        Extensions::get().machines = [] { return MidiPort::names(); };
        MachineOut::instance().start();
    }
    void shutdown() override {
        MidiInput::instance().close();
        MachineOut::instance().stop();
        MidiClock::instance().close();
    }
};

HALFSTAR_IMPLEMENT_MODULE(MidiModule, "HalfstarMidi");

} // namespace halfstar
