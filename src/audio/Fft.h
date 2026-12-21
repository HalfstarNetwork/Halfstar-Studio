#pragma once
// Fourier transform of a power of two, in place: spectrum display and analysis of sounds
#include <cmath>
#include <complex>
#include <vector>

namespace halfstar {

inline void fft(std::vector<std::complex<float>>& a) {
    constexpr float kPi = 3.14159265358979f;
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1) {
        const std::complex<float> step = std::polar(1.f, -2.f * kPi / float(len));
        for (size_t i = 0; i < n; i += len) {
            std::complex<float> w(1.f);
            for (size_t k = 0; k < len / 2; ++k, w *= step) {
                const auto u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
            }
        }
    }
}

} // namespace halfstar
