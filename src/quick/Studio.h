#pragma once
// Bridge between the application (App, AudioEngine, project library) and the
// Qt Quick interface. Registered in QML as the singleton "Studio".
#include <QColor>
#include "core/NoteRecorder.h"

#include <QObject>
#include <QHash>
#include <QString>
#include <QVariantList>

class QWindow;

namespace halfstar {

// Colours and fonts of the current theme, for QML ("Palette" singleton)
class Palette : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool dark READ dark NOTIFY changed)
    Q_PROPERTY(QColor window READ window NOTIFY changed)
    Q_PROPERTY(QColor panel READ panel NOTIFY changed)
    Q_PROPERTY(QColor panelAlt READ panelAlt NOTIFY changed)
    Q_PROPERTY(QColor raised READ raised NOTIFY changed)
    Q_PROPERTY(QColor hover READ hover NOTIFY changed)
    Q_PROPERTY(QColor field READ field NOTIFY changed)
    Q_PROPERTY(QColor border READ border NOTIFY changed)
    Q_PROPERTY(QColor borderStrong READ borderStrong NOTIFY changed)
    Q_PROPERTY(QColor text READ text NOTIFY changed)
    Q_PROPERTY(QColor textDim READ textDim NOTIFY changed)
    Q_PROPERTY(QColor accent READ accent NOTIFY changed)
    Q_PROPERTY(QColor accentSoft READ accentSoft NOTIFY changed)
    Q_PROPERTY(QColor control READ control NOTIFY changed)
    Q_PROPERTY(QColor controlHover READ controlHover NOTIFY changed)
    Q_PROPERTY(QColor menu READ menu NOTIFY changed)
    Q_PROPERTY(QColor selection READ selection NOTIFY changed)
    Q_PROPERTY(QString fontFamily READ fontFamily NOTIFY changed)
    Q_PROPERTY(QString monoFamily READ monoFamily NOTIFY changed)
    Q_PROPERTY(qreal fontSize READ fontSize NOTIFY changed)   // points of the body text
public:
    explicit Palette(QObject* parent = nullptr);
    bool dark() const;
    QColor window() const;
    QColor panel() const;
    QColor panelAlt() const;
    QColor raised() const;
    QColor hover() const;
    QColor field() const;
    QColor border() const;
    QColor borderStrong() const;
    QColor text() const;
    QColor textDim() const;
    QColor accent() const;
    QColor accentSoft() const;
    QColor control() const;
    QColor controlHover() const;
    QColor menu() const;
    QColor selection() const;
    QString fontFamily() const;
    QString monoFamily() const;
    qreal fontSize() const;
    Q_INVOKABLE QColor trackColor(int index) const;
signals:
    void changed();
};

class Studio : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString version READ version CONSTANT)
    Q_PROPERTY(QString channel READ channel CONSTANT)
    Q_PROPERTY(QString projectTitle READ projectTitle NOTIFY titleChanged)
    Q_PROPERTY(bool modified READ modified NOTIFY titleChanged)
    Q_PROPERTY(bool playing READ playing NOTIFY transportChanged)
    Q_PROPERTY(bool looping READ looping NOTIFY transportChanged)
    Q_PROPERTY(bool metronome READ metronome NOTIFY transportChanged)
    // { sound, volume, halves, onlyRecording, countIn }, see AudioEngine::Click
    Q_PROPERTY(QVariantMap click READ click NOTIFY transportChanged)
    Q_PROPERTY(bool recordArmed READ recordArmed NOTIFY transportChanged)
    Q_PROPERTY(bool recordsNotes READ recordsNotes NOTIFY transportChanged)     // what is played on an instrument, not a microphone
    Q_PROPERTY(int noteGrid READ noteGrid NOTIFY transportChanged)              // ticks, 0: as they are played (core/NoteRecorder.h)
    Q_PROPERTY(bool noteHalfway READ noteHalfway NOTIFY transportChanged)
    // Playing by hand (core/Playing.h)
    Q_PROPERTY(int keyOctave READ keyOctave NOTIFY transportChanged)
    Q_PROPERTY(int noteRepeat READ noteRepeat WRITE setNoteRepeat NOTIFY transportChanged)     // ticks, 0: off
    Q_PROPERTY(bool playInScale READ playInScale WRITE setPlayInScale NOTIFY transportChanged)
    // Only the loop section is recorded, after some bars of the song
    Q_PROPERTY(bool punch READ punch WRITE setPunch NOTIFY transportChanged)
    Q_PROPERTY(int punchBars READ punchBars WRITE setPunchBars NOTIFY transportChanged)
    Q_PROPERTY(bool monitoring READ monitoring WRITE setMonitoring NOTIFY transportChanged)     // the singer hears the microphone
    Q_PROPERTY(bool hasInput READ hasInput NOTIFY transportChanged)
    Q_PROPERTY(double inputLevel READ inputLevel NOTIFY tick)       // 0..1, of the microphone
    Q_PROPERTY(bool inputTooLoud READ inputTooLoud NOTIFY tick)     // it was, a moment ago
    Q_PROPERTY(bool writing READ writing NOTIFY transportChanged)       // moves of the knobs become automation
    Q_PROPERTY(double bpm READ bpm NOTIFY transportChanged)
    Q_PROPERTY(QString meter READ meter NOTIFY transportChanged)     // "4/4"
    Q_PROPERTY(QString position READ position NOTIFY tick)
    Q_PROPERTY(double levelLeft READ levelLeft NOTIFY tick)
    Q_PROPERTY(double levelRight READ levelRight NOTIFY tick)
    Q_PROPERTY(int cpu READ cpu NOTIFY tick)                 // percent
    Q_PROPERTY(bool countingIn READ countingIn NOTIFY tick)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY historyChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY historyChanged)
    Q_PROPERTY(QStringList history READ history NOTIFY historyChanged)      // oldest first
    Q_PROPERTY(int historyIndex READ historyIndex NOTIFY historyChanged)    // the step the project is at
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString currentPanel READ currentPanel WRITE setCurrentPanel NOTIFY currentPanelChanged)   // "Mixer"
    Q_PROPERTY(QString appearance READ appearance NOTIFY appearanceChanged)
    Q_PROPERTY(QString accent READ accent NOTIFY appearanceChanged)
public:
    explicit Studio(QObject* parent = nullptr);
    static Studio* instance();

    QString version() const;
    QString channel() const;
    QString projectTitle() const;
    bool modified() const;
    bool playing() const;
    bool looping() const;
    bool metronome() const;
    QVariantMap click() const;
    Q_INVOKABLE void setClick(const QString& what, const QVariant& value);
    bool recordArmed() const;
    bool recordsNotes() const;
    int noteGrid() const;
    bool noteHalfway() const;
    bool punch() const;
    void setPunch(bool on);
    int punchBars() const;
    void setPunchBars(int bars);
    bool monitoring() const;
    void setMonitoring(bool on);
    bool hasInput() const;
    double inputLevel() const { return m_input; }
    std::vector<int> m_recordedTogether;
    bool m_asking = false;      // about plugins that were left closed
    bool inputTooLoud() const { return m_inputClip > 0; }
    Q_INVOKABLE QString monitorDelay() const;       // "12 ms"
    bool writing() const;
    Q_INVOKABLE void setWriting(bool on);
    double bpm() const;
    QString meter() const;
    QString position() const;
    double levelLeft() const { return m_level[0]; }
    double levelRight() const { return m_level[1]; }
    bool canUndo() const;
    bool canRedo() const;
    QStringList history() const;
    int historyIndex() const;
    QString status() const { return m_status; }
    QString currentPanel() const { return m_panel; }
    void setCurrentPanel(const QString& p) { if (p != m_panel) { m_panel = p; emit currentPanelChanged(); } }
    QString appearance() const;
    QString accent() const;

    // --- Transport ---
    Q_INVOKABLE void togglePlay();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void goTo(const QString& where);    // "start", "end", "previous" or "next" (a part of the song, or four bars)
    Q_INVOKABLE void loopSelection();               // the selected clips, or the whole song when there is none
    Q_INVOKABLE void clearMutes();
    Q_INVOKABLE void leaveEditor();         // to choose a project: the song is silent meanwhile          // twice: back to the start of the loop
    Q_INVOKABLE void setRecordArmed(bool on);
    Q_INVOKABLE void recordVoice();     // the microphone, whatever is selected
    Q_INVOKABLE void setNoteTiming(int grid, bool halfway);
    Q_INVOKABLE void shiftKeys(int octaves);    // the letters of the computer keyboard
    int keyOctave() const;
    bool playInScale() const;
    void setPlayInScale(bool on);
    int noteRepeat() const;
    void setNoteRepeat(int ticks);
    Q_INVOKABLE void setLooping(bool on);
    Q_INVOKABLE void setMetronome(bool on);
    Q_INVOKABLE void setBpm(double bpm);
    Q_INVOKABLE void setMeter(int beats, int unit);
    Q_INVOKABLE void commitBpm();
    Q_INVOKABLE void tapTempo();       // call on each tap; the tempo follows from the third one
    // Turns what was just played on the selected instrument into a clip, even without recording
    Q_INVOKABLE void capture();
    int cpu() const;
    bool countingIn() const;

    // --- Edit ---
    Q_INVOKABLE void addTrack();      // the menu of the kinds of tracks, at the mouse
    Q_INVOKABLE void groupTrack();    // a new group around the selected one
    Q_INVOKABLE void renameTrack();   // the selected one (F2)
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    Q_INVOKABLE void goToHistory(int index);

    // --- Projects ---
    Q_INVOKABLE QVariantList projects() const;          // home screen list
    Q_INVOKABLE QVariantList recentProjects(int count) const;
    Q_INVOKABLE QVariantList templates() const;
    Q_INVOKABLE QStringList templateCategories() const;
    Q_INVOKABLE QVariantList quickTemplates(int count) const;   // an empty song, the last ones used, then others
    Q_INVOKABLE bool createProject(const QString& name, const QString& templateId);
    Q_INVOKABLE bool openProject(const QString& path);
    Q_INVOKABLE void openFileDialog();
    Q_INVOKABLE bool save();
    Q_INVOKABLE bool saveAs();
    Q_INVOKABLE bool maybeSave();      // asks to save unsaved changes; false = cancelled
    Q_INVOKABLE void renameProject(const QString& path);
    Q_INVOKABLE void duplicateProject(const QString& path);
    Q_INVOKABLE void trashProject(const QString& path);
    Q_INVOKABLE void pinProject(const QString& path, bool on);
    Q_INVOKABLE void editProjectInfo(const QString& path);  // empty = current project
    Q_INVOKABLE void showVersions();
    Q_INVOKABLE QVariantMap projectInfo(const QString& path) const;   // path empty = the open project
    Q_INVOKABLE QString saveProjectInfo(const QString& path, const QString& title, const QString& tags, const QString& notes,
                                        double bpm, int root, int scale);   // error message or ""
    Q_INVOKABLE QVariantList versions() const;
    Q_INVOKABLE bool hasProjectFile() const;
    Q_INVOKABLE void restoreVersion(const QString& versionPath);
    Q_INVOKABLE void showProjectFolder(const QString& path = QString());
    Q_INVOKABLE void showProjectsFolder();

    // --- Windows and dialogs ---
    Q_INVOKABLE void showExport();
    Q_INVOKABLE void showSettings();
    Q_INVOKABLE void showPlugins();
    Q_INVOKABLE void showGettingStarted();
    Q_INVOKABLE void showAbout();
    Q_INVOKABLE void openUrl(const QString& url);
    Q_INVOKABLE void setAppearance(const QString& mode);
    Q_INVOKABLE QStringList appearances() const;
    Q_INVOKABLE bool requestQuit();
    // Window state helpers: minimizing keeps the maximized state (restores exactly as it was),
    // and the window comes back where it was at the last launch
    Q_PROPERTY(bool automation READ automation CONSTANT)   // screenshots / tests
    bool automation() const;
    Q_INVOKABLE void minimizeWindow(QWindow* w);
    Q_INVOKABLE void toggleMaximized(QWindow* w);
    Q_INVOKABLE void restoreWindowGeometry(QWindow* w);
    Q_INVOKABLE void saveWindowGeometry(QWindow* w, const QRect& normalGeometry);   // false when the user cancelled

    // Instrument tracks (Window › Instruments)
    Q_INVOKABLE QVariantList instrumentTracks() const;
    Q_INVOKABLE void openInstrument(int trackId);

    // Computer-keyboard piano: QML forwards key presses that no control took
    Q_INVOKABLE bool pianoKey(int key, quint32 nativeScanCode, bool pressed, bool autoRepeat);

signals:
    void titleChanged();
    void currentPanelChanged();
    void transportChanged();
    void historyChanged();
    void statusChanged();
    void appearanceChanged();
    void tick();
    void homeRequested();
    void paletteRequested();
    void dialogRequested(const QString& name);
    void projectInfoRequested(const QString& path);
    void tabSwipe(int direction);   // three-finger swipe: +1 next tab, -1 previous   // a QML dialog to open ("export", "settings"...)
    void newProjectRequested();
    void browserPageRequested(int page);
    void panelRequested(const QString& name);
    void shareRequested(const QString& file, const QString& title);   // no file: the project
    void communityRequested();
    void instrumentRequested(int trackId, const QString& name);
    void projectOpened();

private:
    void armFor(int track);
    NoteRecorder m_notes;
    void setStatus(const QString& s, int ms = 6000);
    bool openFile(const QString& path);
    double m_shownBpm = 0;
    double m_level[2] = { 0, 0 };
    int m_cpu = 0;
    unsigned m_beats = 0;
    double m_input = 0;
    int m_inputClip = 0;        // ticks of the clock left
    QString m_status, m_panel;
    void releaseKeys();
    QHash<int, std::pair<int, int>> m_heldKeys;     // key of the computer -> track and note it plays
    QList<qint64> m_taps;
};

} // namespace halfstar
