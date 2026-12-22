#pragma once
// Sends the MIDI clock of the song to a machine, from a thread of its own (see ClockFollower.h)
#include "ClockFollower.h"
#include "MidiPort.h"

#include <QObject>
#include <QStringList>
#include <QTimer>
#include <atomic>
#include <memory>
#include <thread>

namespace halfstar {

class MidiClock : public QObject {
    Q_OBJECT
public:
    static MidiClock& instance();
    QStringList ports() const { return MidiPort::names(); }
    QString currentPort() const { return m_port; }
    bool open(const QString& port);
    void close();                       // the machine is told to stop
    // Milliseconds. The sound takes time to reach the ears, the clock does not
    int delay() const { return m_delay; }
    void setDelay(int ms);

private:
    MidiClock();
    ~MidiClock() override;
    void look();                        // what the thread cannot ask the project itself
    void run();
    std::shared_ptr<MidiPort> m_out;
    QString m_port;
    std::thread m_thread;
    std::atomic<bool> m_on { false };
    std::atomic<int> m_delay { 0 }, m_barTicks { 384 };
    std::atomic<double> m_bpm { 120 };
    QTimer m_timer;
};

} // namespace halfstar
