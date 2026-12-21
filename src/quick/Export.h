#pragma once
// Export (Qt Quick): renders the song to WAV / MP3 / stems for the QML dialog
#include <QObject>

namespace halfstar {

class ExportController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString folder READ folder WRITE setFolder NOTIFY folderChanged)
    Q_PROPERTY(bool mp3Available READ mp3Available CONSTANT)
    Q_PROPERTY(QString lastFile READ lastFile NOTIFY busyChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
public:
    explicit ExportController(QObject* parent = nullptr);
    QString folder() const { return m_folder; }
    void setFolder(const QString& f) { if (f != m_folder) { m_folder = f; emit folderChanged(); } }
    bool mp3Available() const;
    QString lastFile() const { return m_lastFile; }     // the WAV, or the MP3 without one
    Q_INVOKABLE int defaultMp3() const;                 // from the options of the MP3 plugin
    bool busy() const { return m_busy; }
    double progress() const { return m_progress; }

    Q_INVOKABLE QString projectTitle() const;
    Q_INVOKABLE QString scopeText() const;
    Q_INVOKABLE void browse();
    Q_INVOKABLE void cancel() { m_cancel = true; }
    Q_INVOKABLE void openFolder();
    // Returns an error message, or an empty string on success
    Q_INVOKABLE QString run(const QString& name, bool wav, int bits, bool mp3, int kbps, bool stems);

signals:
    void folderChanged();
    void busyChanged();
    void progressChanged();

private:
    QString m_folder;
    QString m_lastFile;
    bool m_busy = false;
    bool m_cancel = false;
    double m_progress = 0;
};

} // namespace halfstar
