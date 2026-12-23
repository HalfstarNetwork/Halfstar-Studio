#pragma once
// How loud a recording is while it is made, for the screen: one value every fiftieth of a second, with its place in
// the song. One thread writes, another one reads, and nobody waits. The last twenty minutes are kept
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

namespace halfstar {

class LivePeaks {
public:
    struct Peak { double tick; float level; };

    void clear() { m_count = 0; m_samples = 0; m_level = 0; }

    void write(const float* L, const float* R, int n, double tick, double sampleRate) {
        for (int i = 0; i < n; ++i) m_level = std::max({ m_level, std::abs(L[i]), std::abs(R[i]) });
        m_samples += n;
        if (m_samples < sampleRate / 50) return;
        const uint32_t at = m_count.load(std::memory_order_relaxed);
        Place& p = m_places[at % KEPT];
        p.tick.store(float(tick), std::memory_order_relaxed);
        p.level.store(m_level, std::memory_order_relaxed);
        m_count.store(at + 1, std::memory_order_release);
        m_samples = 0;
        m_level = 0;
    }

    // Since the recording began, or since the loop came back to its start
    std::vector<Peak> pass() const {
        const uint32_t end = m_count.load(std::memory_order_acquire);
        const uint32_t most = std::min(end, KEPT - 64);         // (what is about to be written over is left out)
        std::vector<Peak> all;
        for (uint32_t i = 1; i <= most; ++i) {
            const Place& p = m_places[(end - i) % KEPT];
            const Peak one { p.tick.load(std::memory_order_relaxed), p.level.load(std::memory_order_relaxed) };
            if (!all.empty() && one.tick > all.back().tick) break;
            all.push_back(one);
        }
        std::reverse(all.begin(), all.end());
        return all;
    }

private:
    static constexpr uint32_t KEPT = 1u << 16;
    struct Place { std::atomic<float> tick { 0 }, level { 0 }; };
    std::unique_ptr<Place[]> m_places = std::make_unique<Place[]>(KEPT);
    std::atomic<uint32_t> m_count { 0 };
    int m_samples = 0;
    float m_level = 0;
};

} // namespace halfstar
