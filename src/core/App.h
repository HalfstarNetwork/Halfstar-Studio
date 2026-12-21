#pragma once
// Application-wide context: current project, audio engine, undo history and
// selection. Panels subscribe to its signals.
#include "Project.h"
#include "audio/AudioEngine.h"

#include <QByteArray>
#include <QObject>
#include <QString>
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
    void selectTrack(int id);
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
    void commit(const QString& label);
    bool canUndo() const { return m_undoIndex > 0; }
    bool canRedo() const { return m_undoIndex + 1 < int(m_history.size()); }
    void undo();
    void redo();

    // --- Files ---
    QString projectPath() const { return m_path; }
    bool isModified() const { return m_modified; }
    void newProject(const QString& templateId = QString()); // default template when empty
    // Saves an untitled project into its own folder in the projects directory
    bool saveAsNew(const QString& name, QString* err);
    // source: file to read (e.g. an autosave); defaults to path
    bool openProject(const QString& path, QString* err, const QString& source = {});
    bool saveProject(const QString& path, QString* err);

    // Folders
    static QString userDir();       // Music/Halfstar Studio
    static QString projectsDir();

    // Creates an automation clip for this parameter in the arrangement
    int createAutomation(const QString& paramId);

    // Notifies the UI and resyncs the engine
    void notifyChanged(bool structural = true);

signals:
    void projectChanged();          // anything may have changed (load, undo...)
    void notesChanged(int patternId);   // notes edited (no engine resync needed)
    void trackSelected(int id);
    void clipSelected(int id);
    void instrumentRequested(int trackId);
    void pianoRollRequested();
    void effectAdded(int trackId, int uid);  // the mixer shows its settings
    void historyChanged();
    void titleChanged();
    void statusMessage(const QString& msg);

private:
    App();
    void autosaveTick();
    void attachProjectFolder();
    void restore(const QByteArray& snapshot);
    void resetHistory();

    Project m_project;
    std::unique_ptr<AudioEngine> m_engine;
    int m_selectedTrack = 0;
    int m_selectedClip = 0;
    std::set<int> m_selectedClips;
    void fixSelection();
    std::vector<std::pair<QString, QByteArray>> m_history;
    int m_undoIndex = -1;
    QString m_path;
    bool m_modified = false;
    qint64 m_lastAutosave = 0;
};

} // namespace halfstar
