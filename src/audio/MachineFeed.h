#pragma once
// The notes of the tracks that play a machine (Track::machine), on their way from the engine to the
// plugin that sends them out. The engine puts them in while it computes the sound, the plugin takes
// them out in a thread of its own. Without a lock nor an allocation
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>

namespace halfstar {

struct MachineEvent {
    enum Kind { Off, On, Bend, Modulation, Silence };   // Silence: every note of every machine ends
    Kind kind = Off;
    int track = 0;
    int key = 0, tag = 0;       // tag: the same for the beginning and the end of a note
    float value = 0;            // On: velocity, Bend: -1..1, Modulation: 0..1
    double at = NOW;            // seconds of sound since the engine started
    static constexpr double NOW = -1;   // played by hand: at once
};

class MachineFeed {
public:
    static constexpr size_t SIZE = 1 << 12;

    // Without anyone to take the notes, none is kept
    void listen(bool on) {
        if (on) m_read = m_written.load();
        m_wanted = on;
    }
    // From the engine, with the project locked
    void push(const MachineEvent& e) {
        const size_t at = m_written.load(std::memory_order_relaxed);
        if (!m_wanted || at - m_read.load(std::memory_order_acquire) >= SIZE) return;
        m_ring[at % SIZE] = e;
        m_written.store(at + 1, std::memory_order_release);
    }
    // From one other thread
    bool pop(MachineEvent& e) {
        const size_t at = m_read.load(std::memory_order_relaxed);
        if (at == m_written.load(std::memory_order_acquire)) return false;
        e = m_ring[at % SIZE];
        m_read.store(at + 1, std::memory_order_release);
        return true;
    }

    // The sound is computed by blocks, that are asked for more or less on time. The earliest ones tell the
    // truth: the others were late. wall: seconds of a steady clock, sound: of what was computed until now
    void tell(double wall, double sound) {
        const double now = wall - sound, before = m_began.load();
        const bool jumped = m_first || std::abs(now - before) > 0.03;     // the sound was cut, or starts
        m_first = false;
        m_began = jumped || now < before ? now : before + (now - before) * 0.002;
    }
    double began() const { return m_began; }    // when the first sound was computed, on the steady clock

private:
    std::array<MachineEvent, SIZE> m_ring {};
    std::atomic<size_t> m_written { 0 }, m_read { 0 };
    std::atomic<bool> m_wanted { false };
    std::atomic<double> m_began { 0 };
    bool m_first = true;
};

} // namespace halfstar
