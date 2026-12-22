#pragma once
// What a track, or the master, has just put out: written by the engine, read by what draws it.
#include <algorithm>
#include <array>
#include <atomic>

namespace halfstar {

class Scope {
public:
    static constexpr int SIZE = 1 << 15;        // samples kept, 0.7 s at 48 kHz
    static constexpr int NOBODY = -1;

    explicit Scope(int track = NOBODY) : m_track(track) {}
    void watch(int track) { m_track.store(track, std::memory_order_relaxed); }
    int track() const { return m_track.load(std::memory_order_relaxed); }

    // tickAt(i): place in the song of sample i, below 0 when it is stopped
    template <class F> void write(const float* L, const float* R, int n, F tickAt) {
        unsigned at = m_head.load(std::memory_order_relaxed);
        for (int i = 0; i < n; ++i, ++at) {
            const size_t k = at % SIZE;
            m_left[k].store(L[i], std::memory_order_relaxed);
            m_right[k].store(R[i], std::memory_order_relaxed);
            m_tick[k].store(tickAt(i), std::memory_order_relaxed);
        }
        m_head.store(at, std::memory_order_release);
    }

    unsigned head() const { return m_head.load(std::memory_order_acquire); }
    struct Point { float left, right, tick; };
    Point at(unsigned index) const {
        const size_t k = index % SIZE;
        return { m_left[k].load(std::memory_order_relaxed), m_right[k].load(std::memory_order_relaxed), m_tick[k].load(std::memory_order_relaxed) };
    }

private:
    std::atomic<int> m_track;
    std::atomic<unsigned> m_head { 0 };
    std::array<std::atomic<float>, SIZE> m_left {}, m_right {}, m_tick {};
};

} // namespace halfstar
