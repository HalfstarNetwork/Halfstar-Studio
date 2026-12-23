#pragma once
// Application-wide context: current project, audio engine, undo history and
// selection. Panels subscribe to its signals.
#include "Project.h"
#include "Snapshot.h"
#include "audio/AudioEngine.h"

#include <QElapsedTimer>
#include <QByteArray>
#include <QHash>
#include <QObject>
#include <QString>
#include <QThreadPool>
#include <memory>
#include <set>
#include <vector>

namespace halfstar {

class App : public QObject {
    Q_OBJECT
public:
    static App& get();
    static void create();
    static void destroy();

    Project& project() { return m_project; }
    AudioEngine& engine() { return *m_engine; }

    // --- Selection ---
    // The selected track (sequencer row, mixer strip, arrangement lane), MASTER_ID for the master
    int selectedTrack() const { return m_selectedTrack; }
    void selectTrack(int id);           // one of several that are picked: they stay picked
    // Several tracks can be picked, to change them together; selectedTrack() is the last one clicked
    std::set<int> selectedTracks() const;
    void selectTracks(const std::set<int>& ids, int current = 0);
    // A click on a track. add: Ctrl, more or less this one; range: Shift, all those up to this one
    void pickTrack(int id, bool add = false, bool range = false);
    // The tracks that a change made on this one is for: those that are picked with it, or it alone
    std::vector<int> tracksWith(int id);
    // The pad being edited on tracks of drum pads (0..15): what the Sequencer writes on an empty row
    int selectedPad() const { return m_selectedPad; }
    void selectPad(int pad) { if (pad == m_selectedPad || pad < 0) return; m_selectedPad = pad; emit padSelected(pad); }
    // The clip picked in the arrangement (0 = none). The Piano roll and the Sequencer show the
    // selected track on the loop section, whatever is picked here.
    int selectedClip() const { return m_selectedClip; }
    void selectClip(int id);
    // Several clips can be picked; selectedClip() is the last one clicked
    const std::set<int>& selectedClips() const { return m_selectedClips; }
    void selectClips(const std::set<int>& ids, int current = 0);
    // Asks the main window to show a track's instrument / the piano roll, moved over a clip
    void openInstrument(int trackId) { selectTrack(trackId); emit instrumentRequested(trackId); }
    void openPianoRoll(int clipId, int tick = -1);
    // Note clip of a track at the loop section (created if needed, linked copies untouched)
    int clipForSection(int trackId, bool create);
    int clipAtTick(int trackId, int tick, bool create);   // the same, anywhere in the section

    // --- History (undo / redo) ---
    // Called after every edit the user finishes.
    // together: small steps that follow each other quickly (the notches of a wheel) are undone at once
    void commit(const QString& label, bool together = false);
    bool canUndo() const { return m_undoIndex > 0; }
    bool canRedo() const { return m_undoIndex + 1 < int(m_history.size()); }
    void undo();
    void redo();
    // Every step, from the oldest; the ones after historyIndex() were undone
    QStringList history() const;
    int historyIndex() const { return m_undoIndex; }
    void goTo(int index);
    // Somebody else changed the project (Sessions): takes the new version, without a step in the
    // history. From then on, undo takes back what was done here and leaves the rest alone.
    void loadShared(const QJsonObject& project);

    // --- Files ---
    QString projectPath() const { return m_path; }
    bool isModified() const { return m_modified; }
    void newProject(const QString& templateId = QString()); // default template when empty
    void takeProject(const Project& p);                     // made elsewhere: not saved yet
    // Saves an untitled project into its own folder in the projects directory
    bool saveAsNew(const QString& name, QString* err);
    // source: file to read (e.g. an autosave); defaults to path
    bool openProject(const QString& path, QString* err, const QString& source = {});
    bool saveProject(const QString& path, QString* err);
    // Writes a copy aside, in the background: a big song takes time to write, and nobody asked for it
    void autosave();
    // Its folder is about to be moved, removed or saved again: the copy is written first
    void waitForAutosave() { m_writer.waitForDone(); }
    // A project was renamed on the disk. If it is the one that is open, it goes on from its new place
    void projectMoved(const QString& from, const QString& to);

    // Folders
    static QString userDir();       // Music/Halfstar Studio
    static QString projectsDir();

    // Creates an automation clip for this parameter in the arrangement
    int createAutomation(const QString& paramId);

    // Something changed that the history does not keep (the inside of a plugin): it has to be saved
    void markModified();
    void startAgain();

    // Notifies the UI and resyncs the engine
    void notifyChanged(bool structural = true);

signals:
    void finishEdits();             // about to undo, redo or save: what is still being typed is committed now
    void marksChanged();            // the colours next to the tracks (Extensions::trackMarks)
    void projectReplaced();         // another project was opened or created
    void projectChanged();          // anything may have changed (load, undo...)
    void notesChanged(int patternId);   // notes edited (no engine resync needed)
    void notePlayed(int track, int key, float velocity);     // on a MIDI keyboard, as it is pressed
    void trackSelected(int id);
    void padSelected(int pad);
    void clipSelected(int id);
    void instrumentRequested(int trackId);
    void pianoRollRequested();
    void lyricsRequested();         // where the words of the song are written
    void controlRequested(const QString& show);     // the tab of the macros, LFOs and controllers; "lfo:<setting>", "macro:<setting>" or nothing to see there
    void effectAdded(int trackId, int uid);  // the mixer shows its settings
    void historyChanged();
    void titleChanged();
    void statusMessage(const QString& msg);

private:
    App();
    void autosaveTick();
    void attachProjectFolder();
    void resetHistory();

    Project m_project;
    std::unique_ptr<AudioEngine> m_engine;
    int m_selectedTrack = 0;
    std::set<int> m_selectedTracks;     // empty when there is only one
    int m_selectedPad = 0;
    int m_selectedClip = 0;
    std::set<int> m_selectedClips;
    void fixSelection(const Clip* was = nullptr);     // was: the selected clip, before what may have replaced it
    void thawChanged();             // frozen tracks that were edited
    Snapshots m_snapshots;
    void step(const Snapshot& from, const Snapshot& to);
    void bringPluginsBack();
    struct Edit { QString label; Snapshot before, after; };
    QElapsedTimer m_together;           // since the last small step
    std::vector<Edit> m_history;        // the first one is the project as it was opened
    Snapshot m_base;                  // the project after the last edit, ours or not
    QHash<int, std::pair<QString, QByteArray>> m_unloaded;  // file and state of the plugins that were removed
    bool m_shared = false;
    int m_undoIndex = -1;
    QString m_path;
    bool m_modified = false;
    qint64 m_lastAutosave = 0;
    QThreadPool m_writer;               // one file at a time
};

// Of the song being edited, for the editors
inline TimeSignature meter() { return App::get().project().meter; }
inline int barTicks() { return meter().barTicks(); }

} // namespace halfstar
