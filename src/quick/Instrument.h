#pragma once
// Instrument tab (Qt Quick): the controller behind one instrument track's
// editor (the waveform of the sampler is in WaveformItem.h).
#include <QColor>
#include <QObject>
#include <QString>

namespace halfstar {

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

    Q_INVOKABLE void loadSampleDialog();
    Q_INVOKABLE void loadSample(const QString& pathOrUrl);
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
    int m_track = 0;
};

} // namespace halfstar
