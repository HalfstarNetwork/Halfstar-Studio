#pragma once
// One band of an equalizer. The plugin filters the sound with it and the editor draws its curve
// with it: what is seen is what is heard.
#include "Dsp.h"

#include <array>
#include <cmath>
#include <string>

namespace halfstar::dsp {

struct EqBand {
    enum Shape { Off, Bell, LowShelf, HighShelf, LowCut, HighCut, Notch };
    static constexpr int MAX_STAGES = 4;

    std::array<Biquad, MAX_STAGES> stages;
    int count = 0;      // filters in use (0: the band does nothing)

    static bool isCut(Shape s) { return s == LowCut || s == HighCut; }
    static bool hasGain(Shape s) { return s == Bell || s == LowShelf || s == HighShelf; }

    // slope: 12, 24 or 48 dB per octave, for the cuts
    void set(Shape shape, float sr, float freq, float gainDb, float q, int slope = 12) {
        count = 0;
        switch (shape) {
        case Off: return;
        case Bell: if (std::abs(gainDb) > 0.05f) stages[size_t(count++)].set(Biquad::Peak, sr, freq, q, gainDb); return;
        case LowShelf: if (std::abs(gainDb) > 0.05f) stages[size_t(count++)].set(Biquad::LowShelf, sr, freq, q, gainDb); return;
        case HighShelf: if (std::abs(gainDb) > 0.05f) stages[size_t(count++)].set(Biquad::HighShelf, sr, freq, q, gainDb); return;
        case Notch: stages[size_t(count++)].set(Biquad::Notch, sr, freq, q); return;
        case LowCut:
        case HighCut: {
            // Butterworth: flat, then straight down. Q above or below 0.707 changes the last stage
            static constexpr float kQ[3][MAX_STAGES] = { { 0.7071f }, { 0.5412f, 1.3066f }, { 0.5098f, 0.6013f, 0.9f, 2.5629f } };
            const int row = slope >= 48 ? 2 : slope >= 24 ? 1 : 0, n = 1 << row;
            for (; count < n; ++count)
                stages[size_t(count)].set(shape == LowCut ? Biquad::HighPass : Biquad::LowPass, sr, freq,
                                          kQ[row][count] * (count == n - 1 ? q / 0.7071f : 1.f));
            return;
        }
        }
    }
    float process(float x, int ch) {
        for (int i = 0; i < count; ++i) x = stages[size_t(i)].process(x, ch);
        return x;
    }
    void reset() { for (auto& s : stages) s.reset(); }
    // Gain at a frequency, in decibels
    double response(double freq, double sr) const {
        double db = 0;
        for (int i = 0; i < count; ++i) db += stages[size_t(i)].response(freq, sr);
        return db;
    }

    // "Bell", "Low cut 24"... as written in the lists of the plugins
    static Shape shapeOf(const std::string& name, int* slope = nullptr) {
        auto starts = [&](const char* s) { return name.rfind(s, 0) == 0; };
        if (slope) *slope = name.find("48") != std::string::npos ? 48 : name.find("24") != std::string::npos ? 24 : 12;
        return starts("Bell") ? Bell : starts("Low shelf") ? LowShelf : starts("High shelf") ? HighShelf
             : starts("Low cut") ? LowCut : starts("High cut") ? HighCut : starts("Notch") ? Notch : Off;
    }
};

} // namespace halfstar::dsp
