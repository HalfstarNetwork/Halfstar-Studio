#pragma once
// A recording that grows while the sound goes on. What is there is never moved: a new reel begins
// when one is full, so that the hundredth minute costs no more than the first
#include <algorithm>
#include <cstddef>
#include <vector>

namespace halfstar {

class Tape {
public:
    void clear() { m_reels.clear(); load(); }

    void write(const float* x, int n) {
        while (n > 0) {
            if (m_reels.empty() || m_reels.back().size() == REEL) load();
            auto& reel = m_reels.back();
            const int now = std::min(n, int(REEL - reel.size()));
            reel.insert(reel.end(), x, x + now);
            x += now;
            n -= now;
        }
    }

    // All of it in one piece. The tape is empty after
    std::vector<float> take() {
        std::vector<float> all;
        size_t length = 0;
        for (const auto& reel : m_reels) length += reel.size();
        all.reserve(length);
        for (const auto& reel : m_reels) all.insert(all.end(), reel.begin(), reel.end());
        m_reels.clear();
        return all;
    }

private:
    static constexpr size_t REEL = 1 << 19;         // eleven seconds
    void load() {
        m_reels.reserve(1024);                      // three hours before the list itself has to move
        m_reels.emplace_back().reserve(REEL);
    }
    std::vector<std::vector<float>> m_reels;
};

} // namespace halfstar
