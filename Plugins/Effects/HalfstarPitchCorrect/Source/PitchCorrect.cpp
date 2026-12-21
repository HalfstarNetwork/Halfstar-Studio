// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Pitch Correct — automatic pitch correction for vocals, from natural
// (slow retune) to the hard "robot" effect (retune speed 0).
//
// Pitch detection: YIN on a 4x decimated mono signal (cheap enough for real time).
// Pitch shifting: two crossfaded delay taps sweeping at the correction ratio
// (a low-latency "rotating head" shifter, ~20 ms, well suited to small shifts).
#include "PitchCorrectParams.h"
#include "halfstar/kit/Dsp.h"
#include "halfstar/kit/Vst3Plugin.h"

#include <array>

namespace halfstar::plugins {

using namespace halfstar::dsp;

class PitchCorrect : public kit::Processor {
public:
    void prepare(float sr) override {
        m_sr = sr;
        m_decim = std::max(1, int(std::round(sr / 12000.f)));
        m_dsr = sr / float(m_decim);
        m_frame.assign(kFrame, 0.f);
        m_diff.assign(kFrame / 2, 0.f);
        m_window = std::max(256, int(sr * 0.03f)); // shifter window (30 ms)
        const int len = m_window * 4 + 8;
        m_delay[0].resize(len);
        m_delay[1].resize(len);
        m_aa.set(Biquad::LowPass, sr, std::min(4000.f, m_dsr * 0.45f), 0.707f);
        reset();
    }
    void reset() override {
        std::fill(m_frame.begin(), m_frame.end(), 0.f);
        m_delay[0].clear(); m_delay[1].clear();
        m_aa.reset();
        m_fill = 0; m_hopCount = 0; m_decimCount = 0;
        m_ratio = 1.f; m_targetRatio = 1.f; m_phase = 0.f; m_detected = 0.f;
    }
    float meter() const override { return std::abs(m_correction); } // semitones of correction (shown as dB-style meter)
    int latency() const override { return m_window / 2; }   // the taps sweep the window: its middle, on average

    void process(float* L, float* R, int n, const float* p, const kit::ProcessContext&, const kit::NoteEvent*, int) override {
        using namespace PitchP;
        const int key = int(p[Key]), scale = int(p[Scale]);
        const float speedMs = p[Speed], amount = p[Amount], mix = p[Mix];
        const float minHz = p[Low];
        const float smooth = speedMs <= 0.5f ? 0.f : std::exp(-1.f / (m_sr * speedMs * 0.001f));
        for (int i = 0; i < n; ++i) {
            const float mono = (L[i] + R[i]) * 0.5f;
            // --- Analysis (decimated)
            const float f = m_aa.process(mono);
            if (++m_decimCount >= m_decim) {
                m_decimCount = 0;
                m_frame[size_t(m_fill)] = f;
                m_fill = (m_fill + 1) % kFrame;
                if (++m_hopCount >= kHop) {
                    m_hopCount = 0;
                    analyse(minHz);
                    if (m_detected > 0.f) {
                        const float midi = 69.f + 12.f * std::log2(m_detected / 440.f);
                        const float target = nearestInScale(midi, key, scale);
                        m_correction = (target - midi) * amount;
                        m_targetRatio = std::pow(2.f, m_correction / 12.f);
                    } else {
                        m_correction = 0.f;
                        m_targetRatio = 1.f;
                    }
                }
            }
            m_ratio = m_targetRatio + (m_ratio - m_targetRatio) * smooth;

            // --- Shifter: two taps, half a window apart, crossfaded with a sine window
            m_delay[0].push(L[i]);
            m_delay[1].push(R[i]);
            m_phase += (1.f - m_ratio) / float(m_window);
            if (m_phase >= 1.f) m_phase -= 1.f;
            if (m_phase < 0.f) m_phase += 1.f;
            float outL = 0, outR = 0;
            for (int tap = 0; tap < 2; ++tap) {
                float ph = m_phase + tap * 0.5f;
                if (ph >= 1.f) ph -= 1.f;
                const float d = 1.f + ph * float(m_window);
                const float g = std::sin(ph * PI);
                outL += m_delay[0].read(d) * g;
                outR += m_delay[1].read(d) * g;
            }
            // Sine windows half a period apart sum to a constant power of ~1.27
            outL *= 0.79f; outR *= 0.79f;
            L[i] = L[i] * (1.f - mix) + outL * mix;
            R[i] = R[i] * (1.f - mix) + outR * mix;
        }
    }

private:
    static constexpr int kFrame = 512; // at ~12 kHz: 43 ms
    static constexpr int kHop = 64;    // ~5 ms

    // YIN (cumulative mean normalized difference) on the circular analysis buffer
    void analyse(float minHz) {
        const int half = kFrame / 2;
        const int maxTau = std::min(half - 1, int(m_dsr / std::max(40.f, minHz)));
        const int minTau = std::max(2, int(m_dsr / 1100.f));
        std::array<float, kFrame> x;
        float energy = 0;
        for (int k = 0; k < kFrame; ++k) { x[size_t(k)] = m_frame[size_t((m_fill + k) % kFrame)]; energy += x[size_t(k)] * x[size_t(k)]; }
        if (energy / kFrame < 1e-6f) { m_detected = 0.f; return; } // silence
        float running = 0;
        m_diff[0] = 1.f;
        int best = -1;
        for (int tau = 1; tau <= maxTau; ++tau) {
            float d = 0;
            for (int j = 0; j < half; ++j) { const float v = x[size_t(j)] - x[size_t(j + tau)]; d += v * v; }
            running += d;
            m_diff[size_t(tau)] = running > 0 ? d * float(tau) / running : 1.f;
            if (best < 0 && tau >= minTau && m_diff[size_t(tau)] < 0.15f) {
                // walk down to the local minimum
                best = tau;
            } else if (best > 0 && tau == best + 1 && m_diff[size_t(tau)] < m_diff[size_t(best)]) {
                best = tau;
            }
        }
        if (best <= 0) { m_detected = 0.f; return; }
        // Parabolic interpolation
        float t = float(best);
        if (best > 1 && best < maxTau) {
            const float a = m_diff[size_t(best - 1)], b = m_diff[size_t(best)], c = m_diff[size_t(best + 1)];
            const float den = a + c - 2 * b;
            if (std::abs(den) > 1e-9f) t += 0.5f * (a - c) / den;
        }
        m_detected = m_dsr / t;
    }

    static float nearestInScale(float midi, int key, int scale) {
        static const std::vector<int> scales[] = {
            { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 }, { 0, 2, 4, 5, 7, 9, 11 }, { 0, 2, 3, 5, 7, 8, 10 },
            { 0, 2, 3, 5, 7, 8, 11 }, { 0, 2, 4, 7, 9 }, { 0, 3, 5, 7, 10 }, { 0, 2, 3, 5, 7, 9, 10 }, { 0, 1, 3, 5, 7, 8, 10 },
        };
        const auto& s = scales[std::clamp(scale, 0, 7)];
        float best = std::round(midi), bestDist = 1e9f;
        const int base = int(std::floor(midi)) - 12;
        for (int k = base; k <= base + 24; ++k) {
            const int pc = ((k - key) % 12 + 12) % 12;
            if (std::find(s.begin(), s.end(), pc) == s.end()) continue;
            const float d = std::abs(float(k) - midi);
            if (d < bestDist) { bestDist = d; best = float(k); }
        }
        return best;
    }

    float m_sr = 48000.f, m_dsr = 12000.f;
    int m_decim = 4, m_decimCount = 0;
    std::vector<float> m_frame, m_diff;
    int m_fill = 0, m_hopCount = 0;
    Biquad m_aa;
    DelayLine m_delay[2];
    int m_window = 1440;
    float m_phase = 0.f, m_ratio = 1.f, m_targetRatio = 1.f, m_detected = 0.f, m_correction = 0.f;
};

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar Pitch Correct", "Fx|Pitch Shift", { 0x5C1E7A2B, 0x94D04F6E, 0xA83B12C7, 0x6F09D5E1 }, false, false, "Correction",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::params::pitchCorrect(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::plugins::PitchCorrect()); } } })
