#include "MidiPort.h"

#include <RtMidi.h>
#include <map>

namespace halfstar {

QStringList MidiPort::names() {
    QStringList l;
    try {
        RtMidiOut look;
        for (unsigned i = 0, n = look.getPortCount(); i < n; ++i) l << QString::fromStdString(look.getPortName(i));
    } catch (...) {}
    return l;
}

std::shared_ptr<MidiPort> MidiPort::open(const QString& name) {
    static std::map<QString, std::weak_ptr<MidiPort>> ports;    // only used by the interface
    if (auto port = ports[name].lock()) return port;
    const int index = int(names().indexOf(name));
    if (index < 0) return {};
    std::shared_ptr<MidiPort> port(new MidiPort);
    try {
        port->m_out = std::make_unique<RtMidiOut>();
        port->m_out->openPort(unsigned(index));
    } catch (...) { return {}; }
    ports[name] = port;
    return port;
}

MidiPort::~MidiPort() {
    if (m_out && m_out->isPortOpen()) try { m_out->closePort(); } catch (...) {}
}

void MidiPort::send(const unsigned char* bytes, size_t count) {
    std::lock_guard g(m_mutex);
    try { m_out->sendMessage(bytes, count); } catch (...) {}        // unplugged
}

} // namespace halfstar
