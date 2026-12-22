#pragma once
// A MIDI output. Windows opens each one only once: whoever needs it shares it
#include <QString>
#include <QStringList>
#include <memory>
#include <mutex>
#include <vector>

class RtMidiOut;

namespace halfstar {

class MidiPort {
public:
    static QStringList names();
    // The one that is already open, or a new one; null when it is not plugged in or used elsewhere
    static std::shared_ptr<MidiPort> open(const QString& name);
    ~MidiPort();
    void send(const unsigned char* bytes, size_t count);    // from any thread

private:
    MidiPort() = default;
    std::unique_ptr<RtMidiOut> m_out;
    std::mutex m_mutex;
};

} // namespace halfstar
