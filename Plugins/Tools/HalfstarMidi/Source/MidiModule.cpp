// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar MIDI — MIDI keyboards (live play and recording) and .mid import/export.
#include "MidiFile.h"
#include "MidiInput.h"
#include "core/App.h"
#include "core/Extensions.h"
#include "ui/SettingsDialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QSettings>

namespace halfstar {

static void startMidiInput() {
    auto& midi = MidiInput::instance();
    const QString saved = QSettings().value("midi/input").toString();
    if (QSettings().value("midi/enabled", true).toBool()) {
        if (!midi.open(saved) && !saved.isEmpty()) midi.open(QString());
    }
    SettingsDialog::registerPage(QStringLiteral("MIDI"), [] {
        auto* page = new QWidget;
        auto* form = new QFormLayout(page);
        auto& midi = MidiInput::instance();
        auto* port = new QComboBox(page);
        port->addItem(QStringLiteral("None"));
        port->addItems(midi.ports());
        port->setCurrentText(midi.currentPort().isEmpty() ? QStringLiteral("None") : midi.currentPort());
        if (midi.ports().isEmpty()) port->setToolTip(QStringLiteral("No MIDI keyboard detected. Plug it in, then reopen Settings."));
        QObject::connect(port, &QComboBox::activated, page, [port](int i) {
            auto& midi = MidiInput::instance();
            if (i == 0) { midi.close(); QSettings().setValue("midi/enabled", false); return; }
            QSettings().setValue("midi/enabled", true);
            midi.open(port->currentText());
        });
        form->addRow(QStringLiteral("MIDI keyboard"), port);
        auto* rec = new QCheckBox(QStringLiteral("Record notes into the pattern while playing"), page);
        rec->setChecked(midi.recording());
        QObject::connect(rec, &QCheckBox::toggled, page, [](bool on) { MidiInput::instance().setRecording(on); });
        form->addRow(QString(), rec);
        auto* tip = new QLabel(QStringLiteral("The keyboard plays the selected instrument. Recorded notes snap to the "
                                              "16th grid and loop with the pattern."), page);
        tip->setWordWrap(true);
        tip->setProperty("dim", true);
        form->addRow(QString(), tip);
        return page;
    });
    QObject::connect(&midi, &MidiInput::portChanged, &App::get(), [](const QString& name) {
        emit App::get().statusMessage(QStringLiteral("MIDI keyboard connected: %1").arg(name));
    });
}

class MidiModule : public Module {
public:
    void startup() override {
        NoteFileFormat f;
        f.name = QStringLiteral("MIDI file");
        f.filter = QStringLiteral("MIDI files (*.mid *.midi)");
        f.extension = QStringLiteral("mid");
        f.read = [](const QString& path, std::vector<NoteTrack>& out, double* bpm, QString* err) {
            std::vector<midi::Track> tracks;
            if (!midi::read(path, tracks, bpm, err)) return false;
            for (auto& t : tracks) out.push_back({ t.name, t.notes });
            return true;
        };
        f.write = [](const QString& path, const std::vector<NoteTrack>& in, double bpm, QString* err) {
            std::vector<midi::Track> tracks;
            for (auto& t : in) tracks.push_back({ t.name, t.notes });
            return midi::write(path, tracks, bpm, err);
        };
        Extensions::get().noteFormats.push_back(f);
        startMidiInput();
    }
    void shutdown() override { MidiInput::instance().close(); }
};

HALFSTAR_IMPLEMENT_MODULE(MidiModule, "HalfstarMidi");

} // namespace halfstar
