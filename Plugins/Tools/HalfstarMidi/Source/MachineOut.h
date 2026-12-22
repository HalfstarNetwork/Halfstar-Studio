#pragma once
// Plays the synths and the drum machines outside the computer: the notes of the tracks that have one
// (Track::machine), sent when they would be heard (see MachinePlayer.h)
#include "MachinePlayer.h"
#include "MidiPort.h"

#include <QObject>
#include <QStringList>
#include <QTimer>
#include <atomic>
#include <map>
#include <mutex>
#include <thread>

namespace halfstar {

class MachineOut : public QObject {
    Q_OBJECT
public:
    static MachineOut& instance();
    void start();
    void stop();                        // no note stays on a machine
    bool connected(const QString& port) const { return m_ports.count(port) > 0; }

private:
    MachineOut();
    void look();                        // which tracks play what, now
    void letGo();                       // the ports can be used by other applications
    void run();
    struct Port { int number; std::shared_ptr<MidiPort> out; };
    std::map<QString, Port> m_ports;    // only used by the interface
    int m_numbers = 0;
    bool m_started = false;
    QStringList m_missing;
    QTimer m_again;                     // for one that is not plugged in yet

    std::mutex m_mutex;                 // for these two, given to the thread
    std::map<int, MachinePlayer::Target> m_targets;
    std::map<int, std::shared_ptr<MidiPort>> m_outs;
    std::atomic<bool> m_on { false };
    std::thread m_thread;
};

} // namespace halfstar
