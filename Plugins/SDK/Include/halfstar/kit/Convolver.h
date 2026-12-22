#pragma once
// Halfstar Plugin Kit — convolution: the sound of a place, a plate or a loudspeaker from its impulse
// response, with no latency. The response can be replaced while it plays, without a click.
//
//   auto room = std::make_unique<dsp::Impulse>(left, right, samples);     // any thread but the audio one
//   convolver.prepare(maxSamples);                                        // allocates
//   convolver.start(room.get());                                          // the audio thread from here on
//   convolver.process(L, R, wetL, wetR, n);
//
// The response is cut in three (Gardner, 1995): 64 samples computed directly, blocks of 64 up to
// 2048, then blocks of 1024 whose work is spread over time, so that no block costs much more
// than the others.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <memory>
#include <vector>

namespace halfstar::dsp {

// In place, of a power of two; real and imaginary parts apart, which compilers turn into vector code
class Fft {
public:
    explicit Fft(int size) : m_size(size), m_swap(size_t(size), 0) {
        for (int i = 1, j = 0; i < size; ++i) {
            int bit = size >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j ^= bit;
            m_swap[size_t(i)] = j;
        }
        for (int half = 1; half < size; half *= 2)
            for (int k = 0; k < half; ++k) {
                const double a = -3.14159265358979323846 * k / half;
                m_cos.push_back(float(std::cos(a)));
                m_sin.push_back(float(std::sin(a)));
            }
    }
    int size() const { return m_size; }
    void forward(float* re, float* im) const {
        for (int i = 0; i < m_size; ++i) if (const int j = m_swap[size_t(i)]; i < j) { std::swap(re[i], re[j]); std::swap(im[i], im[j]); }
        for (int half = 1; half < m_size; half *= 2) {
            const float* c = m_cos.data() + half - 1;
            const float* s = m_sin.data() + half - 1;
            for (int at = 0; at < m_size; at += 2 * half) step(re + at, im + at, re + at + half, im + at + half, c, s, half);
        }
    }
    void inverse(float* re, float* im) const { forward(im, re); }      // times size()

private:
    static void step(float* __restrict ar, float* __restrict ai, float* __restrict br, float* __restrict bi, const float* __restrict c, const float* __restrict s, int n) {
        for (int k = 0; k < n; ++k) {
            const float r = br[k] * c[k] - bi[k] * s[k], i = br[k] * s[k] + bi[k] * c[k];
            br[k] = ar[k] - r;
            bi[k] = ai[k] - i;
            ar[k] += r;
            ai[k] += i;
        }
    }
    int m_size;
    std::vector<int> m_swap;
    std::vector<float> m_cos, m_sin;
};

namespace convolution {
constexpr int SMALL = 64, LARGE = 1024;
constexpr int SMALL_PARTS = 2 * LARGE / SMALL - 1;      // between the direct part and the large blocks
inline const Fft& smallFft() { static const Fft f(2 * SMALL); return f; }
inline const Fft& largeFft() { static const Fft f(2 * LARGE); return f; }
}

// A stereo response, ready to be used
class Impulse {
public:
    Impulse(const float* left, const float* right, int samples) {
        using namespace convolution;
        for (int c = 0; c < 2; ++c) {
            const float* h = c ? right : left;
            for (int k = 0; k < SMALL; ++k) head[size_t(c)][size_t(SMALL - 1 - k)] = k < samples ? h[k] : 0.f;     // backwards
        }
        small = cut(smallFft(), left, right, samples, SMALL, SMALL, SMALL_PARTS, smallParts);
        large = cut(largeFft(), left, right, samples, 2 * LARGE, LARGE, 1 << 20, largeParts);
    }
    std::array<std::array<float, convolution::SMALL>, 2> head;
    std::vector<float> small, large;        // of each part: left re, im, right re, im
    int smallParts = 0, largeParts = 0;

private:
    static std::vector<float> cut(const Fft& fft, const float* left, const float* right, int samples, int from, int block, int most, int& parts) {
        parts = std::clamp((samples - from + block - 1) / block, 0, most);
        const int bins = block + 1;
        std::vector<float> out(size_t(parts) * size_t(bins) * 4), re(size_t(2 * block)), im(size_t(2 * block));
        const float scale = 1.f / float(2 * block);
        for (int p = 0; p < parts; ++p)
            for (int c = 0; c < 2; ++c) {
                std::fill(re.begin(), re.end(), 0.f);
                std::fill(im.begin(), im.end(), 0.f);
                for (int i = 0, at = from + p * block; i < block && at < samples; ++i, ++at) re[size_t(i)] = (c ? right : left)[at] * scale;
                fft.forward(re.data(), im.data());
                float* to = out.data() + (size_t(p) * 4 + size_t(c) * 2) * size_t(bins);
                std::copy_n(re.begin(), bins, to);
                std::copy_n(im.begin(), bins, to + bins);
            }
        return out;
    }
};

class Convolver {
public:
    // Responses can be as long as this
    void prepare(int maxSamples) {
        using namespace convolution;
        smallFft();
        largeFft();
        m_smallPast.assign(size_t(SMALL_PARTS) * (SMALL + 1) * 4, 0.f);
        m_slots = std::max(1, (maxSamples - 2 * LARGE + LARGE - 1) / LARGE);
        m_largePast.assign(size_t(m_slots) * (LARGE + 1) * 4, 0.f);
        for (auto& s : m_sum) s.assign(size_t(LARGE + 1) * 4, 0.f);
        for (auto& o : m_largeOut) for (auto& c : o) c.assign(LARGE, 0.f);
        for (auto& c : m_block) c.assign(2 * LARGE, 0.f);
        m_re.assign(2 * LARGE, 0.f);
        m_im.assign(2 * LARGE, 0.f);
        reset();
    }
    void reset() {
        for (auto* v : { &m_smallPast, &m_largePast, &m_sum[0], &m_sum[1], &m_block[0], &m_block[1] }) std::fill(v->begin(), v->end(), 0.f);
        for (auto& o : m_largeOut) for (auto& c : o) std::fill(c.begin(), c.end(), 0.f);
        for (auto& o : m_smallOut) for (auto& c : o) c.fill(0.f);
        for (auto& c : m_recent) c.fill(0.f);
        m_at = m_tick = m_smallSlot = m_largeSlot = 0;
        if (m_next) { m_now = m_next; m_next = nullptr; }
        m_fade = 0;
    }

    // At once, with what is already ringing: only before the first sound
    void start(const Impulse* i) { m_now = i; m_next = nullptr; m_fade = 0; }
    // Over the next few hundredths of a second. False: one is already on its way
    bool change(const Impulse* i) { if (m_next) return false; m_next = i; m_fade = 0; return true; }
    bool changing() const { return m_next; }
    const Impulse* current() const { return m_now; }       // the one that was there before change() is free once it is not this one

    void process(const float* L, const float* R, float* outL, float* outR, int n) {
        using namespace convolution;
        while (n > 0) {
            const int count = std::min(n, SMALL - m_at);
            const float* in[2] = { L, R };
            float* out[2] = { outL, outR };
            const int begin = m_tick * SMALL + m_at;        // in the large block
            for (size_t c = 0; c < 2; ++c) {
                float* recent = m_recent[c].data();
                std::copy_n(in[c], count, recent + SMALL + m_at);
                for (int i = 0; i < count; ++i) {
                    const float mix = float(begin + i) * (1.f / LARGE);
                    const size_t at = size_t(m_at + i), wide = size_t(begin + i);
                    float near = 0, far = 0;
                    if (m_now) {
                        const float a = m_fade < 2 ? dot(m_now->head[c].data(), recent + at + 1) + m_smallOut[0][c][at] : 0.f;
                        near = a;
                        far = m_largeOut[0][c][wide];
                    }
                    if (m_fade > 0) {
                        const float b = dot(m_next->head[c].data(), recent + at + 1) + m_smallOut[1][c][at];
                        near = m_fade == 1 ? near + (b - near) * mix : b;
                        if (m_fade == 2) far += (m_largeOut[1][c][wide] - far) * mix;
                    }
                    out[c][i] = near + far;
                }
            }
            L += count; R += count; outL += count; outR += count;
            n -= count;
            m_at += count;
            if (m_at == SMALL) { m_at = 0; turn(); }
        }
    }

private:
    static float dot(const float* a, const float* b) {
        // In groups, so that it can be done several at a time
        float s[8] = {};
        for (int i = 0; i < convolution::SMALL; i += 8) for (int k = 0; k < 8; ++k) s[k] += a[i + k] * b[i + k];
        return ((s[0] + s[1]) + (s[2] + s[3])) + ((s[4] + s[5]) + (s[6] + s[7]));
    }
    static void add(float* __restrict sum, const float* __restrict x, const float* __restrict h, int bins) {
        for (int c = 0; c < 2; ++c, sum += 2 * bins, x += 2 * bins, h += 2 * bins)
            multiply(sum, sum + bins, x, x + bins, h, h + bins, bins);
    }
    static void multiply(float* __restrict yr, float* __restrict yi, const float* __restrict xr, const float* __restrict xi, const float* __restrict hr, const float* __restrict hi, int bins) {
        for (int k = 0; k < bins; ++k) {
            yr[k] += xr[k] * hr[k] - xi[k] * hi[k];
            yi[k] += xr[k] * hi[k] + xi[k] * hr[k];
        }
    }
    // Both sides in one transform: the left is its real part, the right the imaginary one
    void analyse(const Fft& fft, const float* l, const float* r, float* to) {
        const int size = fft.size(), bins = size / 2 + 1;
        std::copy_n(l, size, m_re.data());
        std::copy_n(r, size, m_im.data());
        fft.forward(m_re.data(), m_im.data());
        for (int k = 0; k < bins; ++k) {
            const int o = (size - k) % size;
            const float a = m_re[size_t(k)], b = m_im[size_t(k)], c = m_re[size_t(o)], d = m_im[size_t(o)];
            to[k] = 0.5f * (a + c);
            to[bins + k] = 0.5f * (b - d);
            to[2 * bins + k] = 0.5f * (b + d);
            to[3 * bins + k] = 0.5f * (c - a);
        }
    }
    void synthesise(const Fft& fft, const float* from, float* l, float* r) {
        const int size = fft.size(), bins = size / 2 + 1;
        for (int k = 0; k < bins; ++k) {
            const float a = from[k], b = from[bins + k], c = from[2 * bins + k], d = from[3 * bins + k];
            m_re[size_t(k)] = a - d;
            m_im[size_t(k)] = b + c;
            if (k > 0 && k < size / 2) { m_re[size_t(size - k)] = a + d; m_im[size_t(size - k)] = c - b; }
        }
        fft.inverse(m_re.data(), m_im.data());
        std::copy_n(m_re.data() + size / 2, size / 2, l);
        std::copy_n(m_im.data() + size / 2, size / 2, r);
    }

    // The large blocks of this part of the time
    void work(int which, const Impulse* i) {
        using namespace convolution;
        const int parts = i ? std::min(i->largeParts, m_slots) : 0, stride = (LARGE + 1) * 4, ticks = LARGE / SMALL;
        for (int p = parts * m_tick / ticks; p < parts * (m_tick + 1) / ticks; ++p)
            add(m_sum[size_t(which)].data(), m_largePast.data() + size_t((m_largeSlot + m_slots - p) % m_slots) * size_t(stride), i->large.data() + size_t(p) * size_t(stride), LARGE + 1);
    }
    // 64 samples more
    void turn() {
        using namespace convolution;
        for (size_t c = 0; c < 2; ++c) std::copy_n(m_recent[c].data() + SMALL, SMALL, m_block[c].data() + LARGE + m_tick * SMALL);
        work(0, m_fade < 2 ? m_now : nullptr);
        if (m_fade > 0) work(1, m_next);
        if (++m_tick == LARGE / SMALL) {
            m_tick = 0;
            for (size_t w = 0; w < 2; ++w) {
                if (w == 0 || m_fade > 0) synthesise(largeFft(), m_sum[w].data(), m_largeOut[w][0].data(), m_largeOut[w][1].data());
                std::fill(m_sum[w].begin(), m_sum[w].end(), 0.f);
            }
            if (m_fade == 2) {          // the new one alone
                m_now = m_next;
                m_next = nullptr;
                m_fade = 0;
                std::swap(m_largeOut[0], m_largeOut[1]);
            } else if (m_next) ++m_fade;
            m_largeSlot = (m_largeSlot + 1) % m_slots;
            analyse(largeFft(), m_block[0].data(), m_block[1].data(), m_largePast.data() + size_t(m_largeSlot) * (LARGE + 1) * 4);
            for (auto& b : m_block) std::copy_n(b.data() + LARGE, LARGE, b.data());
        }
        const int stride = (SMALL + 1) * 4;
        m_smallSlot = (m_smallSlot + 1) % SMALL_PARTS;
        analyse(smallFft(), m_recent[0].data(), m_recent[1].data(), m_smallPast.data() + size_t(m_smallSlot) * size_t(stride));
        for (size_t w = 0; w < 2; ++w) {
            const Impulse* i = w ? (m_fade > 0 ? m_next : nullptr) : (m_fade < 2 ? m_now : nullptr);
            if (!i) { for (auto& c : m_smallOut[w]) c.fill(0.f); continue; }
            std::array<float, (SMALL + 1) * 4> sum {};
            for (int p = 0; p < i->smallParts; ++p)
                add(sum.data(), m_smallPast.data() + size_t((m_smallSlot + SMALL_PARTS - p) % SMALL_PARTS) * size_t(stride), i->small.data() + size_t(p) * size_t(stride), SMALL + 1);
            synthesise(smallFft(), sum.data(), m_smallOut[w][0].data(), m_smallOut[w][1].data());
        }
        for (auto& r : m_recent) std::copy_n(r.data() + SMALL, SMALL, r.data());
    }

    const Impulse *m_now = nullptr, *m_next = nullptr;
    int m_fade = 0;             // 1: the beginning of the response goes from one to the other, 2: the rest does
    int m_at = 0, m_tick = 0;   // in the small block, and which one it is of the large block
    int m_smallSlot = 0, m_largeSlot = 0, m_slots = 1;
    std::array<std::array<float, 2 * convolution::SMALL>, 2> m_recent {};
    std::array<std::array<std::array<float, convolution::SMALL>, 2>, 2> m_smallOut {};      // of the two responses, both sides
    std::array<std::array<std::vector<float>, 2>, 2> m_largeOut;
    std::array<std::vector<float>, 2> m_sum, m_block;
    std::vector<float> m_smallPast, m_largePast;    // spectra of what came in
    std::vector<float> m_re, m_im;
};

} // namespace halfstar::dsp
