#include "MidiInput.h"
#include "core/App.h"
#include "core/Gestures.h"
#include "core/MidiLinks.h"
#include "core/Playing.h"

#include <QMetaObject>
#include <QSettings>
#include <RtMidi.h>

namespace halfstar {

MidiInput& MidiInput::instance() {
    static MidiInput m;
    return m;
}

MidiInput::MidiInput() {
    try {
        m_in = std::make_unique<RtMidiIn>();
        m_in->ignoreTypes(true, true, true); // no sysex, timing or active sensing
    } catch (...) {
        m_in.reset();
    }
    m_record = QSettings().value("midi/record", false).toBool();
    App::get().engine().setNotesRecorded(m_record);
    Playing::instance();        // made on the main thread
    connect(&m_look, &QTimer::timeout, this, &MidiInput::look);
    m_look.start(1000);
}

MidiInput::~MidiInput() { close(); }

QStringList MidiInput::ports() const {
    QStringList l;
    if (!m_in) return l;
    try {
        const unsigned n = m_in->getPortCount();
        for (unsigned i = 0; i < n; ++i) l << QString::fromStdString(m_in->getPortName(i));
    } catch (...) {}
    return l;
}

bool MidiInput::open(const QString& port) {
    close();
    if (!m_in) return false;
    const QStringList available = ports();
    int index = port.isEmpty() ? (available.isEmpty() ? -1 : 0) : int(available.indexOf(port));
    if (index < 0) return false;
    try {
        m_in->openPort(unsigned(index));
        m_in->setCallback(&MidiInput::callback, this);
    } catch (...) {
        return false;
    }
    m_port = available[index];
    QSettings().setValue("midi/input", m_port);
    emit portChanged(m_port);
    return true;
}

void MidiInput::close() {
    if (m_in && m_in->isPortOpen()) {
        try { m_in->cancelCallback(); m_in->closePort(); } catch (...) {}
    }
    m_port.clear();
    m_lost.clear();
    letGo();
}

void MidiInput::letGo() {
    for (const Held& h : std::exchange(m_held, {})) release(h);
    m_pedal = false;
}

// A keyboard that is unplugged never says that its keys went up: they would sound for ever
void MidiInput::look() {
    if (m_port.isEmpty() && m_lost.isEmpty()) return;
    const QStringList now = ports();
    if (!m_port.isEmpty() && !now.contains(m_port)) {
        const QString gone = m_port;
        close();
        m_lost = gone;
        emit portChanged({});
        emit App::get().statusMessage(QStringLiteral("%1 was unplugged. It will play again when it is back.").arg(gone));
    } else if (!m_lost.isEmpty() && now.contains(m_lost)) open(QString(m_lost));
}

void MidiInput::setRecording(bool on) {
    m_record = on;
    QSettings().setValue("midi/record", on);
    App::get().engine().setNotesRecorded(on);
}

void MidiInput::callback(double, std::vector<unsigned char>* msg, void* user) {
    if (!msg || msg->size() < 2) return;
    static_cast<MidiInput*>(user)->handle((*msg)[0], (*msg)[1], msg->size() > 2 ? (*msg)[2] : 0);
}

void MidiInput::controller(int channel, int number, int value) {
    auto& a = App::get();
    if (number == AudioEngine::kModulationWheel && !MidiLinks::instance().uses(channel, number)) a.engine().setLiveModulation(a.selectedTrack(), float(value) / 127.f);
    else MidiLinks::instance().control(channel, number, value);
}

void MidiInput::pressure(int channel, int value) {
    auto& a = App::get();
    auto& links = MidiLinks::instance();
    if (links.uses(channel, MidiLink::PRESSURE)) links.pressure(channel, value);
    else a.engine().setLivePressure(a.selectedTrack(), float(value) / 127.f);
}

void MidiInput::bend(float amount) {
    auto& a = App::get();
    const float semitones = amount * float(bendRange());
    if (Gestures::instance().writing() && a.engine().isPlaying()) {
        a.engine().setLiveBend(a.selectedTrack(), 0.f);
        Gestures::instance().set(QStringLiteral("tr/%1/bend").arg(a.selectedTrack()), semitones, false);
    } else {
        a.engine().setLiveBend(a.selectedTrack(), semitones);
    }
}

int MidiInput::bendRange() const { return std::clamp(QSettings().value("midi/bendRange", 2).toInt(), 1, 12); }

// Runs on the RtMidi thread: playback goes straight to the engine (thread-safe
// queue); pattern edits are posted to the UI thread.
void MidiInput::handle(unsigned char status, unsigned char d1, unsigned char d2) {
    auto& a = App::get();
    const int kind = status & 0xf0;
    if (kind == 0xb0 && d1 == 64) {     // sustain pedal
        m_pedal = d2 >= 64;
        if (m_pedal) return;
        std::vector<Held> over;
        for (const Held& h : m_held) if (!h.down) over.push_back(h);
        std::erase_if(m_held, [](const Held& h) { return !h.down; });
        for (const Held& h : over) release(h);
        return;
    }
    if (kind == 0xb0 && (d1 == 120 || d1 >= 123)) { letGo(); return; }      // "all notes off", the panic button of a keyboard
    if (kind == 0xb0) {     // a knob or a fader
        QMetaObject::invokeMethod(&a, [channel = status & 0x0f, d1, d2] { MidiInput::instance().controller(channel, d1, d2); }, Qt::QueuedConnection);
        return;
    }
    if (kind == 0xd0 || kind == 0xa0) {     // how hard the keys are held down: all of them, or each
        int value = d1, key = -1;
        if (kind == 0xa0) {
            const auto held = std::find_if(m_held.begin(), m_held.end(), [&](const Held& h) { return h.key == d1; });
            if (held == m_held.end()) return;
            held->pressure = d2;
            key = held->note;
            value = 0;
            for (const Held& h : m_held) value = std::max(value, h.pressure);
        }
        const int now = kind == 0xa0 ? d2 : d1;
        if (now > 0) a.engine().pressRepeat(key, Playing::instance().velocity(float(now) / 127.f));
        press(status & 0x0f, value);
        return;
    }
    if (kind == 0xe0) {     // the pitch wheel, 14 bits, 8192 in the middle
        const int wheel = (int(d2) << 7 | d1) - 8192;
        QMetaObject::invokeMethod(&a, [wheel] { MidiInput::instance().bend(float(wheel) / (wheel > 0 ? 8191.f : 8192.f)); }, Qt::QueuedConnection);
        return;
    }
    const bool on = kind == 0x90 && d2 > 0;
    const bool off = kind == 0x80 || (kind == 0x90 && d2 == 0);
    if (!on && !off) return;
    const auto it = std::find_if(m_held.begin(), m_held.end(), [&](const Held& h) { return h.key == d1; });
    if (on && MidiLinks::instance().usesNote(status & 0x0f, d1)) {      // a pad that launches a clip: it is not played
        QMetaObject::invokeMethod(&a, [channel = status & 0x0f, d1] { MidiLinks::instance().note(channel, d1); }, Qt::QueuedConnection);
        return;
    }
    if (on) {
        if (it != m_held.end()) {       // played again under the pedal
            const Held before = *it;
            m_held.erase(it);
            release(before);
        }
        const int track = a.selectedTrack();
        const auto& hand = Playing::instance();
        const int note = hand.key(d1);
        const float strength = hand.velocity(d2 / 127.f);
        a.engine().liveNote(track, note, strength, true, true);
        m_held.push_back({ d1, note, track, true });
        QMetaObject::invokeMethod(this, [this, track, key = note, velocity = strength] { emit activity(); emit App::get().notePlayed(track, key, velocity); }, Qt::QueuedConnection);
        return;
    }
    if (it == m_held.end()) return;
    it->pressure = 0;
    it->down = false;
    // Some keyboards do not say that nothing presses any more
    if (std::none_of(m_held.begin(), m_held.end(), [](const Held& h) { return h.down; })) press(status & 0x0f, 0);
    if (m_pedal) return;
    const Held h = *it;
    m_held.erase(it);
    release(h);
}

void MidiInput::press(int channel, int value) {
    if (value == m_pressure) return;
    m_pressure = value;
    QMetaObject::invokeMethod(&App::get(), [channel, value] { MidiInput::instance().pressure(channel, value); }, Qt::QueuedConnection);
}

void MidiInput::release(const Held& h) {
    // Two keys can play the same note, when it is moved to the scale: it goes on until both are up
    if (std::none_of(m_held.begin(), m_held.end(), [&](const Held& o) { return o.note == h.note && o.track == h.track; })) App::get().engine().liveNote(h.track, h.note, 0.f, false);
}

} // namespace halfstar
