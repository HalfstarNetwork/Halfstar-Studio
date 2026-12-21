#include "Loudness.h"

#include <algorithm>
#include <cmath>

namespace halfstar {

static constexpr double kPi = 3.14159265358979323846;
static float toLufs(double energy) { return energy > 1e-10 ? float(-0.691 + 10.0 * std::log10(energy)) : Loudness::SILENCE; }

void Loudness::prepare(float sampleRate) {
    const double fs = sampleRate;
    m_hopSize = std::max(1, int(std::lround(fs * 0.1)));
    // The two filters of BS.1770, for any sample rate: the effect of the head, then of the ear
    {
        const double K = std::tan(kPi * 1681.974450955533 / fs), Q = 0.7071752369554196;
        const double Vh = std::pow(10.0, 3.999843853973347 / 20.0), Vb = std::pow(Vh, 0.4996667741545416);
        const double a0 = 1.0 + K / Q + K * K;
        m_shelf = {};
        m_shelf.b0 = (Vh + Vb * K / Q + K * K) / a0;
        m_shelf.b1 = 2.0 * (K * K - Vh) / a0;
        m_shelf.b2 = (Vh - Vb * K / Q + K * K) / a0;
        m_shelf.a1 = 2.0 * (K * K - 1.0) / a0;
        m_shelf.a2 = (1.0 - K / Q + K * K) / a0;
    }
    {
        const double K = std::tan(kPi * 38.13547087602444 / fs), Q = 0.5003270373238773;
        const double a0 = 1.0 + K / Q + K * K;
        m_highPass = {};
        m_highPass.b0 = 1.0;
        m_highPass.b1 = -2.0;
        m_highPass.b2 = 1.0;
        m_highPass.a1 = 2.0 * (K * K - 1.0) / a0;
        m_highPass.a2 = (1.0 - K / Q + K * K) / a0;
    }
    // Four times oversampling: a windowed sinc, cut in four phases
    const int length = TAPS * PHASES;
    for (int i = 0; i < length; ++i) {
        const double x = (i - length / 2) / double(PHASES);
        const double sinc = std::abs(x) < 1e-9 ? 1.0 : std::sin(kPi * x) / (kPi * x);
        const double window = 0.5 + 0.5 * std::cos(2.0 * kPi * (i - length / 2) / double(length));
        m_fir[size_t(i % PHASES)][size_t(i / PHASES)] = float(sinc * window);
    }
    reset();
}

void Loudness::reset() {
    for (Filter* f : { &m_shelf, &m_highPass }) { f->z1.fill(0); f->z2.fill(0); }
    m_hops.fill(0);
    m_hopCount = 0;
    m_inHop = 0;
    m_energy = 0;
    m_momentary = m_shortTerm = SILENCE;
    m_peak = 0;
    m_binEnergy.fill(0);
    m_binCount.fill(0);
    for (auto& p : m_past) p.fill(0);
    m_at = 0;
}

void Loudness::process(const float* L, const float* R, int n) {
    for (int i = 0; i < n; ++i) {
        for (int ch = 0; ch < 2; ++ch) {
            const float x = ch ? R[i] : L[i];
            const double y = m_highPass.run(m_shelf.run(x, ch), ch);
            m_energy += y * y;
            // written twice, so that the last samples are always side by side
            auto& past = m_past[size_t(ch)];
            past[size_t(m_at)] = past[size_t(m_at + TAPS)] = x;
            for (const auto& phase : m_fir) {
                float s = 0;
                for (int k = 0; k < TAPS; ++k) s += phase[size_t(k)] * past[size_t(m_at + TAPS - k)];
                m_peak = std::max(m_peak, std::abs(s));
            }
            m_peak = std::max(m_peak, std::abs(x));
        }
        m_at = (m_at + 1) % TAPS;
        if (++m_inHop >= m_hopSize) hop();
    }
}

void Loudness::hop() {
    m_hops[size_t(m_hopCount % HOPS)] = m_energy / m_hopSize;
    ++m_hopCount;
    m_energy = 0;
    m_inHop = 0;
    const auto mean = [&](int hops) {
        double sum = 0;
        for (int i = 0; i < hops; ++i) if (m_hopCount - 1 - i >= 0) sum += m_hops[size_t((m_hopCount - 1 - i) % HOPS)];
        return sum / hops;
    };
    const double block = mean(4);
    m_momentary = toLufs(block);
    m_shortTerm = toLufs(mean(HOPS));
    if (m_hopCount < 4 || m_momentary < -70.f) return;
    const size_t bin = size_t(std::clamp(int((m_momentary + 70.f) * 10.f), 0, BINS - 1));
    m_binEnergy[bin] += block;
    ++m_binCount[bin];
}

float Loudness::integrated() const {
    const auto from = [&](int first) {
        double sum = 0;
        long long count = 0;
        for (int i = std::max(0, first); i < BINS; ++i) { sum += m_binEnergy[size_t(i)]; count += m_binCount[size_t(i)]; }
        return count ? toLufs(sum / double(count)) : SILENCE;
    };
    const float all = from(0);
    // What is 10 LU under the average (intro, breaks) does not count
    return all <= SILENCE ? SILENCE : from(int(std::ceil((all - 10.f + 70.f) * 10.f)));
}

float Loudness::truePeak() const { return m_peak > 1e-5f ? 20.f * std::log10(m_peak) : SILENCE; }

} // namespace halfstar
