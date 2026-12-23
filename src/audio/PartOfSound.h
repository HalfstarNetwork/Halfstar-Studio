#pragma once
// How much of an effect is heard, and what part of the sound goes through it. The rest waits as long
// as the effect does, and both are put together again: nothing is late, nothing is lost.
#include "core/Project.h"
#include "halfstar/kit/Dsp.h"

#include <algorithm>
#include <array>
#include <vector>

namespace halfstar {

class PartOfSound {
public:
    static constexpr int LONGEST = 512;     // samples in a block
    // Not on the audio thread. late: the delay of the effect
    void prepare(int late) {
        m_late = std::max(0, late);
        for (auto& r : m_ring) r.assign(size_t(m_late + 1), 0.f);
        m_at = 0;
    }
    // Forgets what went through
    void reset() {
        for (auto& r : m_ring) std::fill(r.begin(), r.end(), 0.f);
        for (auto* set : { &m_low, &m_high }) for (auto& f : *set) f.reset();
        m_at = 0;
        m_amount = -1;
        m_silent = false;
    }
    // Around the process() of the effect: what goes through it is left in L and R, then what is heard
    void enter(float* L, float* R, int n, float amount, EffectPart part, float split, float sampleRate) {
        if (m_amount < 0) { m_amount = amount; m_part = part; }
        m_want = part;
        m_to = amount;
        m_active = m_part != EffectPart::All || part != m_part || amount < 1 || m_amount < 1 || m_silent;
        if (!m_active && !m_late) return;
        if (m_part >= EffectPart::Low && (split != m_split || sampleRate != m_rate)) {
            m_split = split;
            m_rate = sampleRate;
            for (auto& f : m_low) f.set(dsp::Biquad::LowPass, sampleRate, split, 0.70710678f);
            for (auto& f : m_high) f.set(dsp::Biquad::HighPass, sampleRate, split, 0.70710678f);
        }
        for (int i = 0; i < n; ++i) {
            float in[2] = { L[i], R[i] }, rest[2] = { 0, 0 };
            switch (m_part) {
            case EffectPart::All: break;
            case EffectPart::Middle:
            case EffectPart::Sides: {
                const float middle = (in[0] + in[1]) * 0.5f, side = (in[0] - in[1]) * 0.5f;
                const bool sides = m_part == EffectPart::Sides;
                in[0] = in[1] = sides ? side : middle;
                rest[0] = sides ? middle : side;
                rest[1] = sides ? middle : -side;
                break;
            }
            case EffectPart::Low:
            case EffectPart::High:
                for (int c = 0; c < 2; ++c) {
                    const float low = m_low[1].process(m_low[0].process(in[c], c), c), high = m_high[1].process(m_high[0].process(in[c], c), c);
                    in[c] = m_part == EffectPart::Low ? low : high;
                    rest[c] = m_part == EffectPart::Low ? high : low;
                }
                break;
            }
            L[i] = in[0];
            R[i] = in[1];
            const size_t size = m_ring[0].size(), out = (m_at + 1) % size;
            m_ring[0][m_at] = in[0];
            m_ring[1][m_at] = in[1];
            m_ring[2][m_at] = rest[0];
            m_ring[3][m_at] = rest[1];
            for (size_t k = 0; k < 4; ++k) m_dry[k][size_t(i)] = m_ring[k][out];
            m_at = out;
        }
    }
    void leave(float* L, float* R, int n) {
        const float from = m_amount;
        m_amount = m_to;
        if (!m_active) return;
        const bool changes = m_want != m_part;      // from one part to another: through a short silence
        for (int i = 0; i < n; ++i) {
            const float k = float(i + 1) / float(n), a = from + (m_to - from) * k;
            const float g = changes ? (m_silent ? 0.f : 1 - k) : m_silent ? k : 1.f;
            const size_t at = size_t(i);
            float l = m_dry[0][at] + (L[i] - m_dry[0][at]) * a, r = m_dry[1][at] + (R[i] - m_dry[1][at]) * a;
            if (m_part == EffectPart::Sides) { l = (l + r) * 0.5f; r = -l; }
            L[i] = (l + m_dry[2][at]) * g;
            R[i] = (r + m_dry[3][at]) * g;
        }
        m_silent = changes;
        if (changes) {
            m_part = m_want;
            for (auto* set : { &m_low, &m_high }) for (auto& f : *set) f.reset();
        }
    }

private:
    int m_late = 0;
    size_t m_at = 0;
    std::array<std::vector<float>, 4> m_ring { std::vector<float>(1), std::vector<float>(1), std::vector<float>(1), std::vector<float>(1) };
    std::array<std::array<float, LONGEST>, 4> m_dry {};     // what goes through, and the rest, late
    float m_amount = -1, m_to = 1;                          // below 0: not played yet
    EffectPart m_part = EffectPart::All, m_want = EffectPart::All;
    bool m_active = false, m_silent = false;
    float m_split = 0, m_rate = 0;
    std::array<dsp::Biquad, 2> m_low, m_high;               // twice each: they add up to the whole sound
};

} // namespace halfstar
