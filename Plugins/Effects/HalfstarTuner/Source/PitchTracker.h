// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#pragma once
// The pitch of a sound that plays one note, from the lowest string of a bass (or an 808) to a flute.
//
// The sound is compared with itself, later and later: where it looks the same again, a period has
// gone by (normalised square difference, McLeod and Wyvill, 2005). The same place is then looked for
// many periods later, which measures it to a small part of a hundredth of a semitone.
#include "halfstar/kit/Dsp.h"

#include <cmath>
#include <vector>

namespace halfstar::tuner {

class PitchTracker {
    static constexpr float LOWEST = 26, HIGHEST = 1600;     // Hz
    float m_rate = 12000;
    int m_step = 4, m_count = 0;
    size_t m_batch = 480;                       // it looks 25 times a second
    dsp::Biquad m_soft[2];
    std::vector<float> m_past, m_same;          // the last moments, and how much each delay looks like none
    std::vector<float> m_waiting;
    float m_hz = 0;

    // The highest point near a delay, between two samples
    static float peak(const std::vector<float>& v, int at) {
        const float a = v[size_t(at) - 1], b = v[size_t(at)], c = v[size_t(at) + 1], d = a - 2 * b + c;
        return float(at) + (d < 0 ? std::clamp(0.5f * (a - c) / d, -0.5f, 0.5f) : 0.f);
    }
    float look() {
        const int size = int(m_past.size()), most = int(m_rate / LOWEST) + 2, window = size - most;
        double energy = 0;
        for (const float x : m_past) energy += double(x) * x;
        if (energy / size < 1e-8) return 0;                 // under -80 dB
        double head = 0, tail = 0;
        for (int i = 0; i < window; ++i) head += double(m_past[size_t(i)]) * m_past[size_t(i)];
        tail = head;
        for (int d = 0; d < most; ++d) {
            const float *a = m_past.data(), *b = a + d;
            float sum[8] = {};
            int i = 0;
            for (; i + 8 <= window; i += 8) for (int k = 0; k < 8; ++k) sum[k] += a[i + k] * b[i + k];
            double same = 0;
            for (const float s : sum) same += double(s);
            for (; i < window; ++i) same += double(a[i]) * b[i];
            m_same[size_t(d)] = float(2 * same / std::max(1e-12, head + tail));
            const double out = double(b[0]), in = double(b[window]);
            tail += in * in - out * out;
        }
        // After the first fall, the first top that is nearly as high as the highest one: a period, not two
        int from = 1;
        while (from < most && m_same[size_t(from)] > 0) ++from;
        float best = 0;
        for (int d = std::max(from, int(m_rate / HIGHEST)); d + 1 < most; ++d) best = std::max(best, m_same[size_t(d)]);
        if (best < 0.85f) return 0;                         // noise, a chord, a drum
        int period = 0;
        for (int d = std::max(from, int(m_rate / HIGHEST)); d + 1 < most && !period; ++d)
            if (m_same[size_t(d)] > best * 0.93f && m_same[size_t(d)] >= m_same[size_t(d) - 1] && m_same[size_t(d)] >= m_same[size_t(d) + 1]) period = d;
        if (!period) return 0;
        float length = peak(m_same, period);
        for (int times = 2; ; times *= 2) {
            const float far = length * float(times);
            if (far + 2 >= float(most)) break;
            int at = int(std::lround(far));
            for (int d = at - 1; d <= at + 1; ++d) if (m_same[size_t(d)] > m_same[size_t(at)]) at = d;
            if (m_same[size_t(at)] < best * 0.75f) break;   // a sound that changes: the first periods only
            length = peak(m_same, at) / float(times);
        }
        return m_rate / length;
    }

public:
    void prepare(float sr) {
        m_step = std::max(1, int(sr / 12000));
        m_rate = sr / float(m_step);
        m_past.assign(size_t(m_rate * 0.13f), 0.f);
        m_same.assign(size_t(m_rate / LOWEST) + 4, 0.f);
        m_batch = size_t(m_rate / 25);
        m_waiting.reserve(m_batch);
        m_soft[0].set(dsp::Biquad::LowPass, sr, 2200, 0.5412f);
        m_soft[1].set(dsp::Biquad::LowPass, sr, 2200, 1.3066f);
        reset();
    }
    void reset() { std::fill(m_past.begin(), m_past.end(), 0.f); for (auto& s : m_soft) s.reset(); m_count = 0; m_hz = 0; m_waiting.clear(); }
    float hz() const { return m_hz; }       // 0: no note
    void process(const float* L, const float* R, int n) {
        for (int i = 0; i < n; ++i) {
            const float x = m_soft[1].process(m_soft[0].process(0.5f * (L[i] + R[i]), 0), 0);
            if (++m_count < m_step) continue;
            m_count = 0;
            m_waiting.push_back(x);
            if (m_waiting.size() < m_batch) continue;
            std::copy(m_past.begin() + std::ptrdiff_t(m_waiting.size()), m_past.end(), m_past.begin());
            std::copy(m_waiting.begin(), m_waiting.end(), m_past.end() - std::ptrdiff_t(m_waiting.size()));
            m_waiting.clear();
            m_hz = look();
        }
    }
};

} // namespace halfstar::tuner
