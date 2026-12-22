#include "LiveInput.h"

#include <algorithm>
#include <cmath>

namespace halfstar {

void LiveInput::push(const float* in, int frames, int channels, int left, int right) {
    size_t w = m_written.load(std::memory_order_relaxed);
    for (int i = 0; i < frames; ++i, ++w) {
        m_l[w % SIZE] = left < 0 ? 0.f : in[i * channels + left];
        m_r[w % SIZE] = right < 0 ? 0.f : in[i * channels + right];
    }
    m_written.store(w, std::memory_order_release);
}

void LiveInput::pull(float* L, float* R, int n, bool on, int block, int period, float sr) {
    const double written = double(m_written.load(std::memory_order_acquire));
    // As little as possible, and enough for both devices to be a little late
    const double wanted = std::min(double(SIZE) / 2, double(block) + period + 96);
    if (m_forget.exchange(false)) { m_running = false; m_gain = 0; m_powerL = m_powerR = 0; m_loud = 0; }
    if (!on && m_gain <= 0) { m_running = false; m_waiting = 0; return; }
    if (!m_running) {
        if (written < wanted) return;
        m_at = written - wanted;
        m_fill = wanted;
        m_running = true;
        m_gain = 0;
    }
    // Lost: a device stopped for a while. It begins again, softly
    if (written - m_at < n + 4 || written - m_at > double(SIZE) - 1024) {
        m_running = false;
        m_gain = 0;
        return;
    }
    // The clocks: a hair faster when too much is waiting, slower when there is too little (at most 0.4 %,
    // a fifteenth of a semitone)
    m_fill += (written - m_at - m_fill) * std::min(1.0, double(n) / (0.5 * sr));
    const double speed = 1 + std::clamp((m_fill - wanted) / wanted * 0.01, -0.004, 0.004);
    m_waiting = float(m_fill);
    const float step = 1.f / (0.008f * sr), forget = 1.f / (0.3f * sr);
    float peak = 0;
    for (int i = 0; i < n; ++i, m_at += speed) {
        const size_t k = size_t(m_at);
        const float x = float(m_at - double(k));
        const auto read = [&](const std::array<float, SIZE>& s) {       // Hermite, between the four around
            const float a = s[(k + SIZE - 1) % SIZE], b = s[k % SIZE], c = s[(k + 1) % SIZE], d = s[(k + 2) % SIZE];
            const float c1 = 0.5f * (c - a), c2 = a - 2.5f * b + 2 * c - 0.5f * d, c3 = 0.5f * (d - a) + 1.5f * (b - c);
            return ((c3 * x + c2) * x + c1) * x + b;
        };
        float l = read(m_l), r = read(m_r);
        m_powerL += (l * l - m_powerL) * forget;
        m_powerR += (r * r - m_powerR) * forget;
        // One microphone on a stereo sound card: in the middle, as its recordings are
        if (m_powerR < m_powerL * 1e-4f) r = l; else if (m_powerL < m_powerR * 1e-4f) l = r;
        m_gain += std::clamp((on ? 1.f : 0.f) - m_gain, -step, step);
        peak = std::max({ peak, std::abs(l), std::abs(r) });
        L[i] += l * m_gain;
        R[i] += r * m_gain;
    }
    // Speakers next to the microphone: the sound goes round and only gets louder. Nobody sings at full
    // scale for that long
    m_loud = peak > 0.97f ? m_loud + float(n) / sr : std::max(0.f, m_loud - 2 * float(n) / sr);
    if (m_loud > 0.4f) { m_loud = 0; m_howled = true; m_forget = true; }
}

} // namespace halfstar
