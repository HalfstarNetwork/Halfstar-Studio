#pragma once
// Knobs of MIDI controllers that move settings of the project ("MIDI learn"). The MIDI plugin
// sends what it receives here; the links are saved with the project (Project::midiLinks).
#include "Project.h"

#include <QObject>
#include <QTimer>
#include <map>

namespace halfstar {

class MidiLinks : public QObject {
    Q_OBJECT
public:
    static MidiLinks& instance();

    // The next controller that moves is linked to this setting (empty: no longer waiting)
    void learn(const QString& paramId);
    QString learning() const { return m_learning; }
    void forget(const QString& paramId);
    static QString describe(const Project& p, const QString& paramId);  // "CC 21, channel 1", or empty

    // Is this controller linked, or waited for?
    bool uses(int channel, int number) const;
    // A controller moved, on the main thread. value: 0..127
    void control(int channel, int number, int value);

signals:
    void changed();         // links, or what is being learned

private:
    MidiLinks();
    void finish();          // the knob is at rest: one step in the history
    // Where a controller was, and what it last set. It takes hold of a setting only when it goes
    // through its value: nothing jumps when a knob is touched
    struct Hold { float position = -1.f; float written = -1.f; bool held = false; };
    std::map<QString, Hold> m_holds;
    QString m_learning, m_moved;
    QTimer m_rest;
};

} // namespace halfstar
