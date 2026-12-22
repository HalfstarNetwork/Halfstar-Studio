#pragma once
// What is learned about a track while the song is rendered: how loud, how high its peaks, and where
// its low notes are between the two speakers
#include "Loudness.h"
#include "halfstar/kit/Dsp.h"

namespace halfstar {

struct TrackMeasure {
    Loudness loudness;
    double left = 0, right = 0;             // energy of each side
    double lowMiddle = 0, lowSides = 0;     // under 120 Hz: what both sides share, and what they do not
    double high = 0;                        // the rest

    void prepare(float sampleRate) {
        loudness.prepare(sampleRate);
        m_low[0].set(dsp::Biquad::LowPass, sampleRate, 120, 0.5412f);
        m_low[1].set(dsp::Biquad::LowPass, sampleRate, 120, 1.3066f);
    }
    void process(const float* L, const float* R, int n) {
        loudness.process(L, R, n);
        for (int i = 0; i < n; ++i) {
            const float l = m_low[1].process(m_low[0].process(L[i], 0), 0), r = m_low[1].process(m_low[0].process(R[i], 1), 1);
            const double m = 0.5 * (l + r), s = 0.5 * (l - r), hl = L[i] - l, hr = R[i] - r;
            left += double(L[i]) * L[i];
            right += double(R[i]) * R[i];
            lowMiddle += m * m;
            lowSides += s * s;
            high += 0.5 * (hl * hl + hr * hr);
        }
    }

private:
    dsp::Biquad m_low[2];
};

} // namespace halfstar
