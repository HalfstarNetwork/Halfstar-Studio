#pragma once
// Basic DSP building blocks: filters, envelopes, oscillators, helpers.
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <vector>
#if defined(__SSE2__) || defined(_M_X64)
#include <immintrin.h>
#endif

namespace halfstar::dsp {

constexpr float PI = 3.14159265358979f;
constexpr float TWO_PI = 6.28318530717959f;

inline float dbToGain(float db) { return std::pow(10.f, db / 20.f); }
inline float gainToDb(float g) { return 20.f * std::log10(std::max(g, 1e-9f)); }
inline float midiToHz(float key) { return 440.f * std::pow(2.f, (key - 69.f) / 12.f); }
inline float faderGain(float v) { return v * v * 1.4125f; } // 0.8 ≈ -0.9 dB, 1.0 = +3 dB
inline void panGains(float pan, float& l, float& r) {
    float a = (std::clamp(pan, -1.f, 1.f) + 1.f) * 0.25f * PI;
    l = std::cos(a) * 1.41421356f; r = std::sin(a) * 1.41421356f;
    l = std::min(l, 1.f); r = std::min(r, 1.f);
}
inline float softClip(float x) { return std::tanh(x); }

// Treats denormal numbers as zero while in scope. Without it, filters and resonators whose
// sound has died away can use a hundred times more CPU than while they were playing.
class NoDenormals {
public:
#if defined(__SSE2__) || defined(_M_X64)
    NoDenormals() : m_saved(_mm_getcsr()) { _mm_setcsr(m_saved | 0x8040); }
    ~NoDenormals() { _mm_setcsr(m_saved); }
private:
    unsigned m_saved;
#elif defined(__aarch64__) && defined(__GNUC__)
    NoDenormals() {
        __asm__ __volatile__("mrs %0, fpcr" : "=r"(m_saved));
        __asm__ __volatile__("msr fpcr, %0" : : "r"(m_saved | (1ull << 24)));
    }
    ~NoDenormals() { __asm__ __volatile__("msr fpcr, %0" : : "r"(m_saved)); }
private:
    unsigned long long m_saved;
#endif
};

// Sine of a phase in turns (1.0 = one cycle), from a table: several times faster than std::sin
inline float fastSine(float turns) {
    static constexpr int size = 2048;
    static const std::vector<float> table = [] {
        std::vector<float> t(size + 1);
        for (int i = 0; i <= size; ++i) t[size_t(i)] = std::sin(TWO_PI * float(i) / float(size));
        return t;
    }();
    const float x = (turns - std::floor(turns)) * float(size);
    const int i = std::min(int(x), size - 1);
    return table[size_t(i)] + (table[size_t(i + 1)] - table[size_t(i)]) * (x - float(i));
}

// Fast pseudo-random generator (noise)
struct Rng {
    uint32_t s = 0x12345678u;
    float next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return float(s) * (2.f / 4294967296.f) - 1.f; }
    // A series of its own for something new, such as a note: how the others draw theirs changes nothing
    void fork(Rng& from) { from.next(); s = (from.s * 2654435761u) | 1u; }
};

// Smoothed parameter (avoids clicks when values change)
struct Smoothed {
    // Counted in double: a delay of thousands of samples would stop moving a few samples too soon
    double cur = 0.0;
    float target = 0.f, coef = 0.999f;
    void setTime(float sr, float seconds = 0.02f) { coef = std::exp(-1.f / std::max(1.f, sr * seconds)); }
    void reset(float v) { cur = target = v; }
    float next() { cur = target + (cur - target) * double(coef); return float(cur); }
};

// Biquad (formulas from R. Bristow-Johnson's "Audio EQ Cookbook")
struct Biquad {
    enum Type { LowPass, HighPass, BandPass, Peak, LowShelf, HighShelf, Notch };
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    float z1[2] = { 0, 0 }, z2[2] = { 0, 0 };
    void set(Type t, float sr, float freq, float q, float gainDb = 0.f) {
        freq = std::clamp(freq, 10.f, sr * 0.49f);
        q = std::max(q, 0.05f);
        float A = std::pow(10.f, gainDb / 40.f);
        float w = TWO_PI * freq / sr, cw = std::cos(w), sw = std::sin(w);
        float alpha = sw / (2.f * q);
        float a0 = 1;
        switch (t) {
        case LowPass: b0 = (1 - cw) / 2; b1 = 1 - cw; b2 = (1 - cw) / 2; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha; break;
        case HighPass: b0 = (1 + cw) / 2; b1 = -(1 + cw); b2 = (1 + cw) / 2; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha; break;
        case BandPass: b0 = alpha; b1 = 0; b2 = -alpha; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha; break;
        case Notch: b0 = 1; b1 = -2 * cw; b2 = 1; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha; break;
        case Peak: b0 = 1 + alpha * A; b1 = -2 * cw; b2 = 1 - alpha * A; a0 = 1 + alpha / A; a1 = -2 * cw; a2 = 1 - alpha / A; break;
        case LowShelf: {
            float s = 2 * std::sqrt(A) * alpha;
            b0 = A * ((A + 1) - (A - 1) * cw + s); b1 = 2 * A * ((A - 1) - (A + 1) * cw); b2 = A * ((A + 1) - (A - 1) * cw - s);
            a0 = (A + 1) + (A - 1) * cw + s; a1 = -2 * ((A - 1) + (A + 1) * cw); a2 = (A + 1) + (A - 1) * cw - s; break;
        }
        case HighShelf: {
            float s = 2 * std::sqrt(A) * alpha;
            b0 = A * ((A + 1) + (A - 1) * cw + s); b1 = -2 * A * ((A - 1) + (A + 1) * cw); b2 = A * ((A + 1) + (A - 1) * cw - s);
            a0 = (A + 1) - (A - 1) * cw + s; a1 = 2 * ((A - 1) - (A + 1) * cw); a2 = (A + 1) - (A - 1) * cw - s; break;
        }
        }
        b0 /= a0; b1 /= a0; b2 /= a0; a1 /= a0; a2 /= a0;
    }
    inline float process(float x, int ch = 0) {
        float y = b0 * x + z1[ch];
        z1[ch] = b1 * x - a1 * y + z2[ch];
        z2[ch] = b2 * x - a2 * y;
        return y;
    }
    void reset() { z1[0] = z1[1] = z2[0] = z2[1] = 0; }
    // Gain at a frequency, in decibels
    double response(double freq, double sampleRate) const {
        const double w = 2.0 * 3.14159265358979323846 * freq / sampleRate, c1 = std::cos(w), s1 = std::sin(w), c2 = std::cos(2 * w), s2 = std::sin(2 * w);
        const double nr = b0 + b1 * c1 + b2 * c2, ni = b1 * s1 + b2 * s2, dr = 1 + a1 * c1 + a2 * c2, di = a1 * s1 + a2 * s2;
        return 10.0 * std::log10(std::max(1e-12, (nr * nr + ni * ni) / std::max(1e-18, dr * dr + di * di)));
    }
};

// State-variable filter (TPT, Zavalishin): stable even under fast modulation
struct Svf {
    float g = 0, k = 1, a1 = 0, a2 = 0, a3 = 0;
    float ic1 = 0, ic2 = 0;
    void set(float sr, float cutoff, float res01) {
        cutoff = std::clamp(cutoff, 15.f, sr * 0.45f);
        g = std::tan(PI * cutoff / sr);
        k = 2.f - 1.96f * std::clamp(res01, 0.f, 1.f);
        a1 = 1.f / (1.f + g * (g + k)); a2 = g * a1; a3 = g * a2;
    }
    // mode: 0 = low-pass, 1 = high-pass, 2 = band-pass
    inline float process(float x, int mode = 0) {
        float v3 = x - ic2;
        float v1 = a1 * ic1 + a2 * v3;
        float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2 * v1 - ic1; ic2 = 2 * v2 - ic2;
        if (mode == 1) return x - k * v1 - v2;
        if (mode == 2) return v1;
        return v2;
    }
    void reset() { ic1 = ic2 = 0; }
    // Gain at a frequency, in decibels, with a part of the sound that goes past the filter (mix below 1)
    double response(double freq, double sampleRate, int mode, double mix = 1) const {
        const std::complex<double> s(0, std::tan(3.14159265358979323846 * std::min(freq / sampleRate, 0.4999)) / double(g));
        const std::complex<double> wet = (mode == 1 ? s * s : mode == 2 ? s : std::complex<double>(1)) / (s * s + double(k) * s + 1.0);
        return 20.0 * std::log10(std::max(1e-6, std::abs(1.0 - mix + mix * wet)));
    }
    // Gain at the cutoff itself, and the resonance that gives it
    static double peakDb(double res01) { return -20.0 * std::log10(2.0 - 1.96 * res01); }
    static double resonanceFor(double db) { return (2.0 - std::pow(10.0, -db / 20.0)) / 1.96; }
};

// Exponential ADSR envelope
struct Adsr {
    enum Stage { Idle, Attack, Decay, Sustain, Release };
    Stage stage = Idle;
    float value = 0, sr = 48000;
    float attack = 0.005f, decay = 0.2f, sustain = 0.7f, release = 0.2f;
    float attackInc = 0, decayCoef = 0, releaseCoef = 0;
    void setup(float sampleRate, float a, float d, float s, float r) {
        sr = sampleRate; attack = a; decay = d; sustain = std::clamp(s, 0.f, 1.f); release = r;
        attackInc = 1.f / std::max(1.f, a * sr);
        decayCoef = std::exp(-4.6f / std::max(1.f, d * sr));
        releaseCoef = std::exp(-4.6f / std::max(1.f, r * sr));
    }
    void gate(bool on) {
        if (on) stage = Attack;
        else if (stage != Idle) stage = Release;
    }
    void kill() { stage = Idle; value = 0; }
    bool active() const { return stage != Idle; }
    inline float next() {
        switch (stage) {
        case Attack:
            value += attackInc;
            if (value >= 1.f) { value = 1.f; stage = Decay; }
            break;
        case Decay:
            value = sustain + (value - sustain) * decayCoef;
            if (value - sustain < 1e-4f) { value = sustain; stage = Sustain; }
            break;
        case Sustain: value = sustain; if (sustain <= 1e-4f) { stage = Idle; value = 0; } break;
        case Release:
            value *= releaseCoef;
            if (value < 1e-5f) { value = 0; stage = Idle; }
            break;
        default: break;
        }
        return value;
    }
};

// PolyBLEP anti-aliased oscillator
struct Osc {
    double phase = 0;
    static inline float blep(double t, double dt) {
        if (t < dt) { t /= dt; return float(t + t - t * t - 1.0); }
        if (t > 1.0 - dt) { t = (t - 1.0) / dt; return float(t * t + t + t + 1.0); }
        return 0.f;
    }
    // wave: 0 saw, 1 square, 2 triangle, 3 sine
    inline float next(int wave, double dt, float& triState) {
        float out;
        switch (wave) {
        case 0: out = float(2.0 * phase - 1.0) - blep(phase, dt); break;
        case 1: {
            out = phase < 0.5 ? 1.f : -1.f;
            out += blep(phase, dt);
            double p2 = phase + 0.5; if (p2 >= 1.0) p2 -= 1.0;
            out -= blep(p2, dt);
            break;
        }
        case 2: {
            float sq = phase < 0.5 ? 1.f : -1.f;
            sq += blep(phase, dt);
            double p2 = phase + 0.5; if (p2 >= 1.0) p2 -= 1.0;
            sq -= blep(p2, dt);
            triState = float(dt) * 4.f * sq + (1.f - float(dt) * 0.5f) * triState; // integrate -> triangle
            out = triState;
            break;
        }
        default: out = std::sin(float(phase) * TWO_PI); break;
        }
        phase += dt;
        if (phase >= 1.0) phase -= 1.0;
        return out;
    }
};

// Circular delay line
struct DelayLine {
    std::vector<float> buf;
    int pos = 0;
    void resize(int n) { buf.assign(size_t(std::max(n, 4)), 0.f); pos = 0; }
    inline void push(float x) { buf[size_t(pos)] = x; if (++pos >= int(buf.size())) pos = 0; }
    inline float read(float delaySamples) const {
        const float d = std::clamp(delaySamples, 1.f, float(buf.size() - 2));
        const int whole = int(d);
        const float f = d - float(whole);           // exact, wherever the line is
        int i0 = pos - whole; if (i0 < 0) i0 += int(buf.size());
        int i1 = i0 - 1; if (i1 < 0) i1 += int(buf.size());
        return buf[size_t(i0)] + (buf[size_t(i1)] - buf[size_t(i0)]) * f;
    }
    void clear() { std::fill(buf.begin(), buf.end(), 0.f); pos = 0; }
};

} // namespace halfstar::dsp
