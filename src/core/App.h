#pragma once
// Application-wide context: current project, audio engine, undo history and
// selection. Panels subscribe to its signals.
#include "Project.h"
#include "audio/AudioEngine.h"

#include <QByteArray>
#include <QObject>
#include <QString>
#include <memory>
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
    int currentPattern() const { return m_currentPattern; }
    void setCurrentPattern(int id);
    int selectedChannel() const { return m_selectedChannel; }
    void selectChannel(int id);
    int selectedTrack() const { return m_selectedTrack; }
    void selectTrack(int t);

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
    void newProject(TemplateStyle style = TemplateStyle::Trap);
    // Saves an untitled project into its own folder in the projects directory
    bool saveAsNew(const QString& name, QString* err);
    // source: file to read (e.g. an autosave); defaults to path
    bool openProject(const QString& path, QString* err, const QString& source = {});
    bool saveProject(const QString& path, QString* err);

    // Folders
    static QString userDir();       // Music/Halfstar Studio
    static QString kitDir();        // generated starter kit
    static QString projectsDir();

    // Creates an automation clip for this parameter in the arrangement
    int createAutomation(const QString& paramId);

    // Notifies the UI and resyncs the engine
    void notifyChanged(bool structural = true);

signals:
    void projectChanged();          // anything may have changed (load, undo...)
    void patternChanged(int id);
    void channelSelected(int id);
    void trackSelected(int t);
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
    int m_currentPattern = 0;
    int m_selectedChannel = 0;
    int m_selectedTrack = 1;
    std::vector<std::pair<QString, QByteArray>> m_history;
    int m_undoIndex = -1;
    QString m_path;
    bool m_modified = false;
    qint64 m_lastAutosave = 0;
};

} // namespace halfstar
