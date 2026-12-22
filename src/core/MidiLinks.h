#pragma once
// Knobs of MIDI controllers that move settings of the project ("MIDI learn"). The MIDI plugin
// sends what it receives here; the links are saved with the project (Project::midiLinks).
#include "Project.h"

#include <QObject>
#include <QTimer>
#include <array>
#include <atomic>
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
    static QString describe(const Project& p, const QString& paramId);  // "CC 21, channel 1", "Pad C2, channel 10", or empty
    static QString label(const Project& p, const QString& paramId);     // name of what is moved or launched, empty when it is gone

    // Is this controller linked, or waited for?
    bool uses(int channel, int number) const;
    // A controller moved, on the main thread. value: 0..127
    void control(int channel, int number, int value);

    // Pads and keys that launch something are not played. From any thread
    bool usesNote(int channel, int key) const { return m_waitsNote || m_notes[size_t((channel & 15) * 128 + (key & 127))]; }
    void note(int channel, int key);        // on the main thread
    // How hard the keys are held down. It moves a setting up from where it rests, and lets go of it
    // with the keys: a macro moves from nothing to all of it. value: 0..127
    void pressure(int channel, int value);

signals:
    void launched(const QString& param);    // "live/..."
    void changed();         // links, or what is being learned

private:
    MidiLinks();
    void finish();          // the knob is at rest: one step in the history
    // Where a controller was, and what it last set. It takes hold of a setting only when it goes
    // through its value: nothing jumps when a knob is touched
    struct Hold { float position = -1.f; float written = -1.f; bool held = false; float rest = -1.f, before = 0.f; };
    std::map<QString, Hold> m_holds;
    QString m_learning, m_moved;
    void listen();                          // which notes are waited for
    std::array<std::atomic<bool>, 16 * 128> m_notes {};
    std::atomic<bool> m_waitsNote { false };
    QTimer m_rest;
};

} // namespace halfstar
