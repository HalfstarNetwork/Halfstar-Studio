// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar MIDI — MIDI keyboards (live play and recording) and .mid import/export.
#include "MidiFile.h"
#include "MidiInput.h"
#include "core/App.h"
#include "core/Extensions.h"

#include <QSettings>

namespace halfstar {

static void startMidiInput() {
    auto& midi = MidiInput::instance();
    const QString saved = QSettings().value("midi/input").toString();
    if (QSettings().value("midi/enabled", true).toBool()) {
        if (!midi.open(saved) && !saved.isEmpty()) midi.open(QString());
    }
    SettingsPageSpec page;
    page.name = QStringLiteral("MIDI");
    page.subtitle = QStringLiteral("Play and record with a MIDI keyboard.");
    page.fields = [] {
        auto& midi = MidiInput::instance();
        QStringList ports { QStringLiteral("None") };
        ports << midi.ports();
        const QString cur = midi.currentPort().isEmpty() ? QStringLiteral("None") : midi.currentPort();
        return QVariantList {
            QVariantMap { { "id", "port" }, { "kind", "choice" }, { "label", QStringLiteral("MIDI keyboard") },
                          { "options", ports }, { "value", cur } },
            QVariantMap { { "id", "record" }, { "kind", "check" }, { "label", QStringLiteral("Record notes into the clip while playing") },
                          { "value", midi.recording() } },
            QVariantMap { { "id", "tip" }, { "kind", "hint" },
                          { "label", midi.ports().isEmpty()
                                ? QStringLiteral("No MIDI keyboard detected. Plug it in, then reopen Settings.")
                                : QStringLiteral("The keyboard plays the selected instrument. Recorded notes snap to the 16th grid and loop with the clip.") } },
        };
    };
    page.set = [](const QString& id, const QVariant& v) {
        auto& midi = MidiInput::instance();
        if (id == QStringLiteral("port")) {
            const QString name = v.toString();
            if (name == QStringLiteral("None")) { midi.close(); QSettings().setValue("midi/enabled", false); return; }
            QSettings().setValue("midi/enabled", true);
            midi.open(name);
        } else if (id == QStringLiteral("record")) {
            midi.setRecording(v.toBool());
        }
    };
    Extensions::get().settingsPages.push_back(page);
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
