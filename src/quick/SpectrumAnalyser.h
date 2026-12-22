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
    bool updateAgainst(int trackId);        // the other track that is looked at (AudioEngine::against)
    const std::vector<float>& now() const { return m_now; }     // decibels of this moment
    // 0..1, one per band: the level falls slowly, the peak even more slowly
    const std::vector<float>& level() const { return m_level; }
    const std::vector<float>& hold() const { return m_hold; }
    static double frequency(double band);

    static constexpr int SIZE = 4096;
    // Of SIZE samples: decibels of each band, tilted 3 dB per octave as ears and mixes are
    static std::vector<float> decibels(const std::vector<float>& in, double sampleRate);
    static float height(float db);              // 0..1: from -78 dB to 0 dB

private:
    bool take(const std::vector<float>& in, double sampleRate);
    std::vector<float> m_now = std::vector<float>(BANDS, -200.f);
    std::vector<float> m_level = std::vector<float>(BANDS, 0.f), m_hold = m_level;
    bool m_quiet = true;
};

} // namespace halfstar
