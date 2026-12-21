// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#pragma once
// The wavetables of Halfstar Wave. Each one is a formula that changes from its first frame to its
// last one: no file is loaded, and every sound is original. The frames are kept at several
// levels of detail, so that high notes never contain what the sample rate cannot carry.
#include <array>
#include <complex>
#include <string>
#include <vector>

namespace halfstar::plugins {

class WaveTables {
public:
    static constexpr int FRAMES = 32;
    static constexpr int SIZE = 4096;           // samples of a cycle at the first level
    static constexpr int LEVELS = 10;           // each one has half the harmonics of the previous one
    static constexpr int HARMONICS = SIZE / 8;  // of the first level: the wave is read between samples, which needs some margin

    static const std::vector<std::string>& names();
    static const WaveTables& get();             // built once, by the first instrument

    // Highest level of detail that a note can use: `step` is its frequency over the sample rate
    static int levelFor(double step);
    static int sizeOf(int level) { return level < 3 ? SIZE >> level : SIZE >> 3; }
    // One cycle, followed by its first sample again
    const float* frame(int table, int frame, int level) const {
        return m_data.data() + size_t(table * FRAMES + frame) * m_stride + m_offset[size_t(level)];
    }
    // The wave between two frames (position 0..1), phase 0..1
    float read(int table, float position, float phase) const;

private:
    WaveTables();
    std::array<size_t, LEVELS> m_offset {};
    size_t m_stride = 0;
    std::vector<float> m_data;
};

} // namespace halfstar::plugins
