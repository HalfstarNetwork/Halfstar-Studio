#include "SpectrumAnalyser.h"
#include "audio/Fft.h"
#include "core/App.h"

#include <algorithm>
#include <cmath>

namespace halfstar {

double SpectrumAnalyser::frequency(double band) { return LOW * std::pow(HIGH / LOW, band / BANDS); }

float SpectrumAnalyser::height(float db) { return std::clamp((db + 78.f) / 78.f, 0.f, 1.f); }

std::vector<float> SpectrumAnalyser::decibels(const std::vector<float>& in, double sampleRate) {
    std::vector<std::complex<float>> a(SIZE);
    for (int i = 0; i < SIZE; ++i) a[size_t(i)] = in[size_t(i)] * (0.5f - 0.5f * std::cos(2.f * float(M_PI) * float(i) / SIZE));
    fft(a);
    const double perBin = sampleRate / SIZE;
    std::vector<float> out(BANDS);
    for (int b = 0; b < BANDS; ++b) {
        const double f0 = frequency(b), f1 = frequency(b + 1);
        const int from = std::clamp(int(f0 / perBin), 1, SIZE / 2 - 1), to = std::clamp(int(std::ceil(f1 / perBin)), from + 1, SIZE / 2);
        float m = 0;
        for (int i = from; i < to; ++i) m = std::max(m, std::abs(a[size_t(i)]));
        out[size_t(b)] = 20.f * std::log10(m * 4.f / SIZE + 1e-9f) + 3.f * float(std::log2(f0 / 1000.0));
    }
    return out;
}

bool SpectrumAnalyser::update(int trackId) {
    auto& engine = App::get().engine();
    engine.setScope(trackId);
    std::vector<float> in(SIZE);
    engine.readScope(in.data(), SIZE);
    return take(in, engine.sampleRate());
}

bool SpectrumAnalyser::updateAgainst(int trackId) {
    auto& engine = App::get().engine();
    Scope& scope = engine.against();
    scope.watch(trackId);
    std::vector<float> in(SIZE);
    const unsigned head = scope.head();
    for (int i = 0; i < SIZE; ++i) { const auto p = scope.at(head - unsigned(SIZE) + unsigned(i)); in[size_t(i)] = (p.left + p.right) * 0.5f; }
    return take(in, engine.sampleRate());
}

bool SpectrumAnalyser::take(const std::vector<float>& in, double sampleRate) {
    float peak = 0;
    for (float v : in) peak = std::max(peak, std::abs(v));
    if (peak < 1e-5f && m_quiet) { std::fill(m_now.begin(), m_now.end(), -200.f); return false; }
    m_now = decibels(in, sampleRate);
    const auto& db = m_now;
    bool any = false;
    for (int b = 0; b < BANDS; ++b) {
        m_level[size_t(b)] = std::max(height(db[size_t(b)]), m_level[size_t(b)] - 0.03f);
        m_hold[size_t(b)] = std::max(m_level[size_t(b)], m_hold[size_t(b)] - 0.006f);
        any |= m_hold[size_t(b)] > 0.f;
    }
    m_quiet = !any;
    return true;
}

} // namespace halfstar
