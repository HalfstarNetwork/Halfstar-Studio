// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#include "WaveTables.h"

#include <algorithm>
#include <cmath>

namespace halfstar::plugins {

namespace {

constexpr double PI = 3.14159265358979323846;
using Spectrum = std::vector<std::complex<double>>;

// Fourier transform in place; inverse without the division by the size
void transform(Spectrum& a, bool inverse) {
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1) {
        const auto step = std::polar(1.0, (inverse ? 2 : -2) * PI / double(len));
        for (size_t i = 0; i < n; i += len) {
            std::complex<double> w(1.0);
            for (size_t k = 0; k < len / 2; ++k, w *= step) {
                const auto u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
            }
        }
    }
}

double mix(double a, double b, double t) { return a + (b - a) * t; }
double saw(double x) { return 1.0 - 2.0 * (x - std::floor(x)); }
double sine(double x) { return std::sin(2 * PI * x); }

// Waves given by their shape: x is the phase (0..1), t the position in the table (0..1)
double basic(double x, double t) {
    const double triangle = 1.0 - 4.0 * std::abs(std::fmod(x + 0.25, 1.0) - 0.5), square = x < 0.5 ? 1.0 : -1.0;
    const double shapes[] = { sine(x), triangle, saw(x), square };
    const double at = t * 3;
    const int i = std::min(2, int(at));
    return mix(shapes[i], shapes[i + 1], at - i);
}
double pulse(double x, double t) { return x < mix(0.5, 0.03, t) ? 1.0 : -1.0; }
double sync(double x, double t) { return saw(x * mix(1, 7, t)) * (1.0 - x * x * x * x); }
double fold(double x, double t) { return std::sin(sine(x) * mix(1.0, 9.0, t * t) + t * 0.7); }
double fm(double x, double t) { return std::sin(2 * PI * x + mix(0, 5.5, t) * sine(2 * x)); }
double digital(double x, double t) {
    const double steps = std::exp2(mix(5.0, 1.0, t)), hold = std::exp2(mix(6.0, 2.6, t));
    return std::round(sine(std::floor(x * hold) / hold) * steps) / steps;
}

// Waves given by their harmonics: h is 1 for the note itself
double organ(int h, double t) {
    // drawbars that are pulled out one after the other
    static const int bars[] = { 1, 2, 3, 4, 6, 8, 10, 12, 16 };
    for (int i = 0; i < 9; ++i) if (bars[i] == h) return std::clamp(t * 9 - i + 1, 0.0, 1.0) / std::sqrt(double(i + 1));
    return 0;
}
double voice(int h, double t) {
    // A, E, I, O, U: what the mouth keeps of a voice that sings around A2
    static const double mouths[5][3] = { { 800, 1150, 2900 }, { 400, 1700, 2600 }, { 300, 2250, 3000 }, { 450, 800, 2830 }, { 325, 700, 2700 } };
    const double at = t * 4, hz = h * 110.0;
    const int i = std::min(3, int(at));
    double a = 0;
    for (int f = 0; f < 3; ++f) {
        const double centre = mix(mouths[i][f], mouths[i + 1][f], at - i), width = 90 + 50 * f;
        const double d = (hz - centre) / width;
        a += (f == 0 ? 1.0 : f == 1 ? 0.55 : 0.3) / (1 + d * d);
    }
    return a + 0.05 / h;
}
double comb(int h, double t) { return std::abs(std::cos(PI * h * mix(0.02, 0.5, t))) / h; }
double glass(int h, double t) {
    static const int partials[] = { 1, 4, 7, 11, 16, 22, 29, 37 };
    for (int i = 0; i < 8; ++i) if (partials[i] == h) return std::exp(-i * mix(1.6, 0.15, t));
    return 0;
}

struct Recipe {
    const char* name;
    double (*shape)(double x, double t);
    double (*harmonic)(int h, double t);
};
const Recipe kRecipes[] = {
    { "Basic shapes", basic, nullptr }, { "Pulse", pulse, nullptr }, { "Sync", sync, nullptr }, { "Fold", fold, nullptr },
    { "Digital", digital, nullptr },    { "FM", fm, nullptr },       { "Voice", nullptr, voice }, { "Organ", nullptr, organ },
    { "Comb", nullptr, comb },          { "Glass", nullptr, glass },
};

// Harmonics 1 to HARMONICS of a frame
Spectrum harmonicsOf(const Recipe& r, double t) {
    Spectrum out(WaveTables::HARMONICS + 1);
    if (r.harmonic) {
        // Phases that never line up: rounder waves, which can be louder
        for (int h = 1; h <= WaveTables::HARMONICS; ++h) out[size_t(h)] = std::polar(r.harmonic(h, t), -PI / 2 + PI * h * h * 0.013);
        return out;
    }
    constexpr int over = 2;     // read twice as finely: less of what folds back
    Spectrum a(size_t(WaveTables::SIZE * over));
    for (size_t i = 0; i < a.size(); ++i) a[i] = r.shape((double(i) + 0.5) / double(a.size()), t);
    transform(a, false);
    for (int h = 1; h <= WaveTables::HARMONICS; ++h) out[size_t(h)] = a[size_t(h)] * (2.0 / double(a.size()));
    return out;
}

} // namespace

const std::vector<std::string>& WaveTables::names() {
    static const std::vector<std::string> list = [] {
        std::vector<std::string> l;
        for (const auto& r : kRecipes) l.push_back(r.name);
        return l;
    }();
    return list;
}

const WaveTables& WaveTables::get() {
    static const WaveTables tables;
    return tables;
}

int WaveTables::levelFor(double step) {
    int level = 0;
    while (level < LEVELS - 1 && (HARMONICS >> level) * step > 0.47) ++level;
    return level;
}

WaveTables::WaveTables() {
    for (int l = 0; l < LEVELS; ++l) { m_offset[size_t(l)] = m_stride; m_stride += size_t(sizeOf(l)) + 1; }
    const int tables = int(std::size(kRecipes));
    m_data.resize(size_t(tables * FRAMES) * m_stride);
    for (int k = 0; k < tables; ++k)
        for (int f = 0; f < FRAMES; ++f) {
            const Spectrum h = harmonicsOf(kRecipes[k], double(f) / (FRAMES - 1));
            // Every frame as loud as the others
            double power = 0;
            for (const auto& c : h) power += std::norm(c) / 2;
            const double gain = 0.5 / std::sqrt(std::max(power, 1e-9));
            for (int l = 0; l < LEVELS; ++l) {
                const int size = sizeOf(l);
                Spectrum a(static_cast<size_t>(size));
                const int top = std::min(HARMONICS >> l, size / 2 - 1);
                for (int i = 1; i <= top; ++i) a[size_t(i)] = h[size_t(i)] * gain;
                transform(a, true);
                float* out = m_data.data() + size_t(k * FRAMES + f) * m_stride + m_offset[size_t(l)];
                for (int i = 0; i < size; ++i) out[i] = float(a[size_t(i)].real());
                out[size] = out[0];
            }
        }
}

float WaveTables::read(int table, float position, float phase) const {
    const float at = std::clamp(position, 0.f, 1.f) * (FRAMES - 1);
    const int f = std::min(int(at), FRAMES - 2);
    const size_t i = std::min(size_t((phase - std::floor(phase)) * SIZE), size_t(SIZE - 1));
    const float a = frame(table, f, 0)[i], b = frame(table, f + 1, 0)[i];
    return a + (b - a) * (at - float(f));
}

} // namespace halfstar::plugins
