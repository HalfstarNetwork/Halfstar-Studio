#include "MachineOut.h"
#include "MidiClock.h"
#include "core/App.h"

#include <algorithm>
#include <chrono>
#include <set>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <timeapi.h>
#endif

namespace halfstar {

MachineOut& MachineOut::instance() {
    static MachineOut out;
    return out;
}

MachineOut::MachineOut() {
    m_again.setInterval(3000);
    connect(&m_again, &QTimer::timeout, this, &MachineOut::look);
}

void MachineOut::start() {
    if (m_started) return;
    m_started = true;
    connect(&App::get(), &App::projectChanged, this, &MachineOut::look);
    look();
}

void MachineOut::stop() {
    disconnect(&App::get(), nullptr, this, nullptr);
    m_started = false;
    m_again.stop();
    letGo();
}

void MachineOut::letGo() {
    m_on = false;
    if (m_thread.joinable()) m_thread.join();
    m_ports.clear();
    m_outs.clear();
    m_targets.clear();
}

void MachineOut::look() {
    if (!m_started) return;
    std::map<int, std::pair<QString, int>> wanted;
    {
        auto& p = App::get().project();
        auto g = p.lock();
        for (const Track& t : p.tracks) if (t.isInstrument() && !t.machine.isEmpty()) wanted[t.id] = { t.machine, t.machineChannel - 1 };
    }
    if (wanted.empty()) {
        if (!m_ports.empty()) letGo();
        m_missing.clear();
        m_again.stop();
        return;
    }
    std::set<QString> names;
    for (const auto& [id, w] : wanted) names.insert(w.first);
    QStringList missing;
    for (const QString& name : names) {
        if (m_ports.count(name)) continue;
        if (auto out = MidiPort::open(name)) m_ports[name] = { ++m_numbers, out };
        else missing << name;
    }
    if (missing != m_missing) {
        for (const QString& name : missing) if (!m_missing.contains(name)) emit App::get().statusMessage(QStringLiteral("%1 is not there. Plug it in and turn it on: its tracks play as soon as it is found.").arg(name));
        for (const QString& name : m_missing) if (m_ports.count(name)) emit App::get().statusMessage(QStringLiteral("%1 is connected").arg(name));
        m_missing = missing;
    }
    if (missing.isEmpty()) m_again.stop();
    else if (!m_again.isActive()) m_again.start();

    std::map<int, MachinePlayer::Target> targets;
    for (const auto& [id, w] : wanted) if (const auto it = m_ports.find(w.first); it != m_ports.end()) targets[id] = { it->second.number, w.second };
    {
        std::lock_guard g(m_mutex);
        m_targets = targets;
        for (const auto& [name, port] : m_ports) m_outs[port.number] = port.out;    // those that are left are let go with the thread
    }
    if (!targets.empty() && !m_on) {
        if (m_thread.joinable()) m_thread.join();
        m_on = true;
        m_thread = std::thread([this] { run(); });
    }
}

void MachineOut::run() {
#ifdef _WIN32
    timeBeginPeriod(1);         // otherwise a pause lasts up to 16 ms
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
#endif
    using Time = std::chrono::steady_clock;
    auto& engine = App::get().engine();
    MachineFeed& feed = engine.machines();
    MachinePlayer player;
    std::vector<MachinePlayer::Message> messages;
    std::map<int, std::shared_ptr<MidiPort>> outs;
    const auto send = [&] {
        for (const auto& m : messages) if (const auto it = outs.find(m.port); it != outs.end()) it->second->send(m.bytes, 3);
        messages.clear();
    };
    feed.listen(true);
    for (auto next = Time::now(); m_on; std::this_thread::sleep_until(next)) {
        next = std::max(next + std::chrono::milliseconds(1), Time::now());
        if (std::unique_lock g(m_mutex, std::try_to_lock); g) {
            player.aim(m_targets, messages);
            if (outs.size() != m_outs.size()) outs = m_outs;
        }
        MachineEvent e;
        while (feed.pop(e)) player.take(e, messages);
        // What is computed now is heard a little later
        const double now = std::chrono::duration<double>(Time::now().time_since_epoch()).count();
        player.advance(now - feed.began() - (engine.latencyMs() + MidiClock::instance().delay()) / 1000.0, messages);
        send();
    }
    feed.listen(false);
    player.endAll(messages);
    send();
#ifdef _WIN32
    timeEndPeriod(1);
#endif
}

} // namespace halfstar
