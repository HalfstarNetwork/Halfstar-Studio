// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Score — music written on staves, as on paper.
#include "ImportScore.h"
#include "MusicFont.h"
#include "MusicXml.h"
#include "ScoreView.h"
#include "core/App.h"
#include "core/Extensions.h"
#include "core/Section.h"
#include "core/PluginManager.h"
#include "quick/Studio.h"

#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>
#include <QtQml>

namespace halfstar {

namespace score {
void importScore() {
    const QString title = QStringLiteral("Open a MusicXML score");
    const QString path = QFileDialog::getOpenFileName(nullptr, title, {}, QStringLiteral("MusicXML (*.musicxml *.mxl *.xml)"));
    if (path.isEmpty()) return;
    std::vector<NoteTrack> tracks;
    double bpm = 0;
    TimeSignature meter { 0, 0 };
    QString error;
    if (!readXml(path, tracks, &bpm, &error, &meter)) { QMessageBox::warning(nullptr, title, error); return; }
    std::erase_if(tracks, [](const NoteTrack& t) { return t.notes.empty(); });
    if (tracks.empty()) { QMessageBox::information(nullptr, title, QStringLiteral("This score contains no notes.")); return; }
    auto& a = App::get();
    int first = 0;
    {
        auto g = a.project().lock();
        Project& p = a.project();
        if (p.clips.empty() && bpm >= 20 && bpm <= 400) p.bpm = bpm;        // an empty project takes the tempo of the score
        if (p.clips.empty() && meter.valid()) section::setMeter(p, meter);
        for (const auto& t : tracks) {
            const QString name = t.name.trimmed().isEmpty() ? QFileInfo(path).completeBaseName() : t.name.trimmed();
            Track& track = p.addTrack(TrackKind::Instrument, InstrumentType::Synth, name.left(24));
            track.params = defaultValues(instrumentParams(InstrumentType::Synth));
            track.written = t.written;
            if (!first) first = track.id;
            int end = p.meter.barTicks();
            for (const Note& n : t.notes) end = std::max(end, n.start + n.length);
            end = p.meter.roundUp(end);
            p.pattern(p.addNoteClip(track.id, 0, end, end).patternId)->notes = t.notes;
        }
        ++p.structureVersion;
    }
    a.notifyChanged(true);
    a.commit(title);
    a.selectTrack(first);
    emit a.statusMessage(QStringLiteral("%1 tracks added from %2").arg(tracks.size()).arg(QFileInfo(path).fileName()));
}
} // namespace score

class ScoreModule : public Module {
public:
    void startup() override {
        const QString name = QStringLiteral("HalfstarScore");
        if (const auto* d = PluginManager::instance().find(name)) score::MusicFont::get().load(d->contentDir(QStringLiteral("Fonts/Bravura.otf")));
        qmlRegisterType<score::ScoreView>("Halfstar.Score", 1, 0, "ScoreView");
        qmlRegisterType<score::MusicSign>("Halfstar.Score", 1, 0, "MusicSign");
        auto& x = Extensions::get();
        PluginView tab { name, QStringLiteral("tab"), QStringLiteral("ScorePanel.qml") };
        tab.title = QStringLiteral("Score");
        tab.icon = QStringLiteral("score");
        tab.tip = QStringLiteral("The notes of the selected track on staves, as on paper: write, change, print");
        x.views.push_back(tab);
        const QString key = tab.key();
        for (const char* place : { "pianoroll", "sequencer" })
            x.actions.push_back({ name, QStringLiteral("Score: write on staves"), QStringLiteral("score"), QString::fromLatin1(place), QStringLiteral("Score\nThe same notes on staves, as on paper"),
                                  [key] { if (auto* s = Studio::instance()) emit s->panelRequested(key); } });
        NoteFileFormat f;
        f.name = QStringLiteral("MusicXML score");
        f.filter = QStringLiteral("MusicXML (*.musicxml *.mxl *.xml)");
        f.extension = QStringLiteral("musicxml");
        f.read = [](const QString& path, std::vector<NoteTrack>& tracks, double* bpm, QString* error) { return score::readXml(path, tracks, bpm, error); };
        f.write = [](const QString& path, const std::vector<NoteTrack>& tracks, double bpm, QString* error) {
            return score::writeXml(path, score::fromNotes(tracks, bpm), tracks.empty() ? QString() : tracks.front().name, {}, error);
        };
        x.noteFormats.push_back(f);
    }
};

HALFSTAR_IMPLEMENT_MODULE(ScoreModule, "HalfstarScore");

} // namespace halfstar
