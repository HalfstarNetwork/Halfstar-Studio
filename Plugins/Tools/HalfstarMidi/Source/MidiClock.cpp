#include "MidiClock.h"
#include "core/App.h"

#include <QSettings>
#include <RtMidi.h>
#include <algorithm>
#include <chrono>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <timeapi.h>
#endif

namespace halfstar {

MidiClock& MidiClock::instance() {
    static MidiClock clock;
    return clock;
}

MidiClock::MidiClock() {
    try { m_out = std::make_unique<RtMidiOut>(); } catch (...) { m_out.reset(); }
    m_delay = std::clamp(QSettings().value("midi/clockDelay", 0).toInt(), 0, 200);
    m_timer.setInterval(20);
    connect(&m_timer, &QTimer::timeout, this, &MidiClock::look);
}

MidiClock::~MidiClock() { close(); }

QStringList MidiClock::ports() const {
    QStringList l;
    try {
        RtMidiOut look;         // not the one that the thread uses
        for (unsigned i = 0, n = look.getPortCount(); i < n; ++i) l << QString::fromStdString(look.getPortName(i));
    } catch (...) {}
    return l;
}

bool MidiClock::open(const QString& port) {
    close();
    const int index = int(ports().indexOf(port));
    if (index < 0 || !m_out) return false;
    try { m_out->openPort(unsigned(index)); } catch (...) { return false; }
    m_port = port;
    look();
    m_timer.start();
    m_on = true;
    m_thread = std::thread([this] { run(); });
    return true;
}

void MidiClock::close() {
    m_timer.stop();
    m_on = false;
    if (m_thread.joinable()) m_thread.join();
    if (m_out && m_out->isPortOpen()) try { m_out->closePort(); } catch (...) {}
    m_port.clear();
}

void MidiClock::setDelay(int ms) {
    m_delay = std::clamp(ms, 0, 200);
    QSettings().setValue("midi/clockDelay", m_delay.load());
}

void MidiClock::look() {
    auto& a = App::get();
    const double at = a.engine().positionTicks();
    auto g = a.project().lock();
    m_bpm = a.project().tempoAt(at);
    m_barTicks = a.project().meter.barTicks();
}

void MidiClock::run() {
#ifdef _WIN32
    timeBeginPeriod(1);         // otherwise a pause lasts up to 16 ms
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
#endif
    using Time = std::chrono::steady_clock;
    const auto& engine = App::get().engine();
    ClockFollower follower;
    std::vector<ClockFollower::Message> messages;
    std::vector<unsigned char> bytes;
    bool running = false;
    const auto send = [&](const ClockFollower::Message& m) {
        bytes.assign(1, m.status);
        if (m.status == ClockFollower::POSITION) { bytes.push_back(m.position & 0x7f); bytes.push_back(m.position >> 7 & 0x7f); }
        try { m_out->sendMessage(&bytes); } catch (...) {}      // unplugged
        if (m.status == ClockFollower::START || m.status == ClockFollower::GO_ON) running = true;
        if (m.status == ClockFollower::STOP) running = false;
    };
    for (auto next = Time::now(); m_on; std::this_thread::sleep_until(next)) {
        next = std::max(next + std::chrono::milliseconds(1), Time::now());
        const double now = std::chrono::duration<double>(Time::now().time_since_epoch()).count(), bpm = m_bpm;
        // An export is no song that plays; neither is a count-in
        const bool playing = engine.isPlaying() && !engine.isExporting() && !engine.countingIn();
        // What is computed now is heard a little later
        const double late = (engine.latencyMs() + m_delay) / 1000.0 * bpm * 96 / 60;
        messages.clear();
        follower.advance(now, playing, engine.positionTicks(), late, bpm, m_barTicks, messages);
        for (const auto& m : messages) send(m);
    }
    if (running) send({ ClockFollower::STOP });
#ifdef _WIN32
    timeEndPeriod(1);
#endif
}

} // namespace halfstar
