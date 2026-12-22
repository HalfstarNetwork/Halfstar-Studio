#pragma once
// Halfstar Plugin Kit — change the spectrum of a stereo sound, frame by frame.
//
//   dsp::Spectral spectral;
//   spectral.prepare(2048);                       // allocates; the sound comes out latency() samples later
//   spectral.process(L, R, n, [&](const float* power, float* gain, int bins) {
//       // power: of both sides together, 1 for a sine at full level; gain: 1 for each bin, to be changed
//   });
//
// Frames overlap by three quarters. A gain is the same on both sides, so that nothing moves in the
// stereo image; with all of them at 1 the sound comes out as it was.
#include "halfstar/kit/Convolver.h"

namespace halfstar::dsp {

class Spectral {
public:
    // size: a power of two
    void prepare(int size) {
        m_size = size;
        m_hop = size / 4;
        m_fft = std::make_unique<Fft>(size);
        m_window.resize(size_t(size));
        for (int i = 0; i < size; ++i) m_window[size_t(i)] = float(std::sin(3.14159265358979323846 * (i + 0.5) / size));     // its square adds up to 2
        for (auto& v : m_in) v.assign(size_t(size), 0.f);
        for (auto& v : m_out) v.assign(size_t(size), 0.f);
        for (auto* v : { &m_re, &m_im }) v->assign(size_t(size), 0.f);
        m_power.assign(size_t(bins()), 0.f);
        m_gain.assign(size_t(bins()), 1.f);
        reset();
    }
    void reset() {
        for (auto& v : m_in) std::fill(v.begin(), v.end(), 0.f);
        for (auto& v : m_out) std::fill(v.begin(), v.end(), 0.f);
        m_at = 0;
    }
    int latency() const { return m_size; }
    int bins() const { return m_size / 2 + 1; }
    int hop() const { return m_hop; }
    static float frequency(int bin, int size, float sampleRate) { return float(bin) * sampleRate / float(size); }

    template <class Change>
    void process(float* L, float* R, int n, Change&& change) {
        float* io[2] = { L, R };
        while (n > 0) {
            const int count = std::min(n, m_hop - m_at);
            for (size_t c = 0; c < 2; ++c) {
                std::copy_n(io[c], count, m_in[c].data() + m_size - m_hop + m_at);
                std::copy_n(m_out[c].data() + m_at, count, io[c]);
                io[c] += count;
            }
            n -= count;
            m_at += count;
            if (m_at == m_hop) { m_at = 0; frame(change); }
        }
    }

private:
    template <class Change>
    void frame(Change&& change) {
        // The left side is the real part, the right one the imaginary part: a gain that is the same for
        // a frequency and its mirror applies to both at once
        const int size = m_size;
        for (int i = 0; i < size; ++i) {
            m_re[size_t(i)] = m_in[0][size_t(i)] * m_window[size_t(i)];
            m_im[size_t(i)] = m_in[1][size_t(i)] * m_window[size_t(i)];
        }
        m_fft->forward(m_re.data(), m_im.data());
        const float unit = 0.5f * 2.4674f * 4.f / (float(size) * float(size));      // the sum of the window is size * 2 / pi
        for (int k = 0; k < bins(); ++k) {
            const size_t a = size_t(k), b = size_t((size - k) % size);
            m_power[a] = (m_re[a] * m_re[a] + m_im[a] * m_im[a] + m_re[b] * m_re[b] + m_im[b] * m_im[b]) * unit * 0.5f;
            m_gain[a] = 1;
        }
        change(static_cast<const float*>(m_power.data()), m_gain.data(), bins());
        for (int k = 0; k < bins(); ++k) {
            const size_t a = size_t(k), b = size_t((size - k) % size);
            const float g = m_gain[a];
            m_re[a] *= g;
            m_im[a] *= g;
            if (b != a) { m_re[b] *= g; m_im[b] *= g; }
        }
        m_fft->inverse(m_re.data(), m_im.data());
        const float scale = 0.5f / float(size);
        for (size_t c = 0; c < 2; ++c) {
            auto& out = m_out[c];
            std::copy(out.begin() + m_hop, out.end(), out.begin());
            std::fill(out.end() - m_hop, out.end(), 0.f);
            const auto& from = c ? m_im : m_re;
            for (int i = 0; i < size; ++i) out[size_t(i)] += from[size_t(i)] * m_window[size_t(i)] * scale;
            std::copy(m_in[c].begin() + m_hop, m_in[c].end(), m_in[c].begin());
        }
    }

    int m_size = 0, m_hop = 1, m_at = 0;
    std::unique_ptr<Fft> m_fft;
    std::vector<float> m_window, m_re, m_im, m_power, m_gain;
    std::array<std::vector<float>, 2> m_in, m_out;
};

} // namespace halfstar::dsp
