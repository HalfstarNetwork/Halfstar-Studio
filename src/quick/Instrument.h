#pragma once
// Instrument tab (Qt Quick): the controller behind one instrument track's
// editor (the waveform of the sampler is in WaveformItem.h).
#include <QColor>
#include <QObject>
#include <QString>
#include <QVariantMap>
#include <functional>

namespace halfstar {

struct Track;

class InstrumentController : public QObject {
    Q_OBJECT
    Q_PROPERTY(int trackId READ trackId WRITE setTrackId NOTIFY trackIdChanged)
    Q_PROPERTY(bool exists READ exists NOTIFY changed)
    Q_PROPERTY(QString name READ name NOTIFY changed)
    Q_PROPERTY(QString subtitle READ subtitle NOTIFY changed)
    Q_PROPERTY(QColor color READ color NOTIFY changed)
    Q_PROPERTY(QString type READ type NOTIFY changed)            // "sampler", "808", "synth", "vst3"
    Q_PROPERTY(int typeIndex READ typeIndex NOTIFY changed)
    Q_PROPERTY(QString pluginName READ pluginName NOTIFY changed)
    Q_PROPERTY(QString presetKind READ presetKind NOTIFY changed)
    Q_PROPERTY(QString prefix READ prefix NOTIFY changed)
    Q_PROPERTY(QString hint READ hint NOTIFY changed)
    Q_PROPERTY(QVariantMap givenSound READ givenSound NOTIFY changed)       // of a plugin that takes one: title, tip, file, name, lost
    Q_PROPERTY(QStringList bankPresets READ bankPresets NOTIFY changed)     // of a SoundFont
    Q_PROPERTY(int bankPreset READ bankPreset WRITE setBankPreset NOTIFY changed)
public:
    explicit InstrumentController(QObject* parent = nullptr);
    int trackId() const { return m_track; }
    void setTrackId(int id);
    bool exists() const;
    QString name() const;
    QString subtitle() const;
    QColor color() const;
    QString type() const;
    int typeIndex() const;
    QString pluginName() const;
    QString presetKind() const;
    QString prefix() const { return QStringLiteral("tr/%1/p/").arg(m_track); }
    QString hint() const;
    QVariantMap givenSound() const;
    QStringList bankPresets() const;
    int bankPreset() const;
    void setBankPreset(int preset);

    Q_INVOKABLE void loadSampleDialog();
    Q_INVOKABLE void loadSample(const QString& pathOrUrl);
    Q_INVOKABLE void chooseSound();
    Q_INVOKABLE void giveSound(const QString& pathOrUrl);    // "": none
    Q_INVOKABLE void loadBankDialog();
    Q_INVOKABLE void loadBank(const QString& pathOrUrl);
    Q_INVOKABLE void makeBank();            // from recordings of notes
    Q_INVOKABLE void slicesToLoop();
    Q_INVOKABLE void openPluginEditor();
    // Sampler: a new file replaces the sound, the original is kept. "crop" (from Start to End),
    // "trim" (silence at both ends), "normalize"
    Q_INVOKABLE void editSound(const QString& what);
    Q_INVOKABLE void findNote();                         // tunes the sampler to the note it hears
    Q_INVOKABLE void onParamEdited(const QString& id);   // keeps the slices in step

signals:
    void trackIdChanged();
    void changed();

private:
    void updateSlices();
    QString bankPath() const;
    void editBank(const QString& label, const std::function<void(Track&)>& change);
    int m_track = 0;
};

} // namespace halfstar
