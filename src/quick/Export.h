#pragma once
// Export (Qt Quick): renders the song to WAV / MP3 / stems for the QML dialog
#include <QObject>

namespace halfstar {

class ExportController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString folder READ folder WRITE setFolder NOTIFY folderChanged)
    Q_PROPERTY(bool mp3Available READ mp3Available CONSTANT)
    Q_PROPERTY(bool flacAvailable READ flacAvailable CONSTANT)
    Q_PROPERTY(QString lastFile READ lastFile NOTIFY busyChanged)
    Q_PROPERTY(QString report READ report NOTIFY busyChanged)
    Q_PROPERTY(QString artist READ artist WRITE setArtist NOTIFY artistChanged)     // kept for the next songs
    // The voice of the producer, for a second copy of the song. All are kept for the next songs
    Q_PROPERTY(QString voiceTag READ voiceTag NOTIFY voiceTagChanged)       // its name, empty: none is chosen
    Q_PROPERTY(int tagEvery READ tagEvery WRITE setTagEvery NOTIFY voiceTagChanged)
    Q_PROPERTY(bool tagged READ tagged WRITE setTagged NOTIFY voiceTagChanged)
    Q_PROPERTY(bool named READ named WRITE setNamed NOTIFY namedChanged)    // the tempo and the key in the name of the file
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
public:
    explicit ExportController(QObject* parent = nullptr);
    QString folder() const { return m_folder; }
    void setFolder(const QString& f) { if (f != m_folder) { m_folder = f; emit folderChanged(); } }
    bool mp3Available() const;
    bool flacAvailable() const;
    QString artist() const { return m_artist; }
    void setArtist(const QString& a);
    QString report() const { return m_report; }         // loudness of the file, in plain words
    QString lastFile() const { return m_lastFile; }     // the WAV, or the MP3 without one
    Q_INVOKABLE int defaultMp3() const;                 // from the options of the MP3 plugin
    bool busy() const { return m_busy; }
    double progress() const { return m_progress; }

    QString voiceTag() const;
    int tagEvery() const;
    void setTagEvery(int bars);
    bool tagged() const;
    void setTagged(bool on);
    bool named() const;
    void setNamed(bool on);
    Q_INVOKABLE void chooseVoiceTag();
    Q_INVOKABLE void hearVoiceTag();

    Q_INVOKABLE QString projectTitle() const;
    Q_INVOKABLE QString fileName() const;       // the title, with the tempo and the key when they are wanted
    Q_INVOKABLE QString scopeText(int part) const;
    Q_INVOKABLE void browse();
    Q_INVOKABLE void cancel() { m_cancel = true; }
    Q_INVOKABLE void openFolder();
    Q_INVOKABLE QStringList parts() const;      // whole song, loop section (with its bars)...
    // part: index in parts(). level: 0 as mixed, 1 highest peak at -1 dB, otherwise a loudness (LUFS)
    // Returns an error message, or an empty string on success
    Q_INVOKABLE QString run(const QString& name, bool wav, int bits, bool flac, int flacBits, bool mp3, int kbps, bool stems, int part, double level);

signals:
    void folderChanged();
    void artistChanged();
    void voiceTagChanged();
    void namedChanged();
    void busyChanged();
    void progressChanged();

private:
    QString m_folder, m_artist;
    QString m_lastFile, m_report;
    bool m_busy = false;
    bool m_cancel = false;
    double m_progress = 0;
};

} // namespace halfstar
