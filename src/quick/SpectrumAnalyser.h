#pragma once
// What is heard on a track, frequency by frequency: levels for the painted items that show it
#include <vector>

namespace halfstar {

class SpectrumAnalyser {
public:
    static constexpr int BANDS = 120;
    static constexpr double LOW = 25, HIGH = 20000;     // Hz

    // Listens to a track; false when nothing changed since the last time (silence)
    bool update(int trackId);
    // 0..1, one per band: the level falls slowly, the peak even more slowly
    const std::vector<float>& level() const { return m_level; }
    const std::vector<float>& hold() const { return m_hold; }
    static double frequency(double band);

private:
    static constexpr int SIZE = 4096;
    std::vector<float> m_level = std::vector<float>(BANDS, 0.f), m_hold = m_level;
    bool m_quiet = true;
};

} // namespace halfstar
