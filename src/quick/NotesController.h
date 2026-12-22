#pragma once
// The notes of the selected track, for the editors that plugins draw in QML ("Notes" singleton).
// Positions are ticks of the section shown by the Sequencer: 96 to a quarter note, 384 to a bar.
#include <QObject>
#include <QVariantList>

namespace halfstar {

class NotesController : public QObject {
    Q_OBJECT
    Q_PROPERTY(int track READ track NOTIFY changed)             // 0: no instrument is selected
    Q_PROPERTY(QString trackName READ trackName NOTIFY changed)
    Q_PROPERTY(int length READ length NOTIFY changed)           // of the section
    Q_PROPERTY(int scaleRoot READ scaleRoot NOTIFY changed)     // 0 = C
    Q_PROPERTY(QString scale READ scale NOTIFY changed)
    // [{ index, start, length, key, velocity }]; key 60 is middle C, velocity goes from 0 to 1
    Q_PROPERTY(QVariantList notes READ notes NOTIFY changed)
    Q_PROPERTY(double position READ position NOTIFY moved)      // of the playhead, -1 outside the section
public:
    explicit NotesController(QObject* parent = nullptr);
    int track() const;
    QString trackName() const;
    int length() const;
    int scaleRoot() const;
    QString scale() const;
    QVariantList notes() const;
    double position() const { return m_position; }

    // Edits are heard at once; commit() makes one step of the history of all those before it
    Q_INVOKABLE int add(int start, int length, int key, double velocity = 0.8);     // its index, -1: no room
    Q_INVOKABLE void change(int index, const QVariantMap& values);                  // { start, length, key, velocity }
    Q_INVOKABLE void remove(int index);         // the indices after it move
    Q_INVOKABLE void commit(const QString& label);
    Q_INVOKABLE void play(int key, bool on, double velocity = 0.8);

signals:
    void changed();
    void moved();

private:
    double m_position = -1;
};

} // namespace halfstar
