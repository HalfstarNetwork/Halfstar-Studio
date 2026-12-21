// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#pragma once
// Sound generator: processing, genre voices and drum loops used by the genre packs.
#include "Voices.h"

#include <array>

namespace halfstar::soundgen {

// ---------------------------------------------------------------------------
// Processing
// ---------------------------------------------------------------------------
template <class F> Buf each(Buf b, F f) {
    for (int i = 0; i < b.n(); ++i) { b.l[size_t(i)] = f(b.l[size_t(i)], b.t(i), 0); b.r[size_t(i)] = f(b.r[size_t(i)], b.t(i), 1); }
    return b;
}

inline Buf drive(Buf b, float amount, float peak = 0.9f) {
    b = each(std::move(b), [=](float x, float, int) { return std::tanh(x * amount); });
    b.normalize(peak);
    return b;
}

// Hard clipping: the flat-topped punch of modern drums
inline Buf clip(Buf b, float amount, float peak = 0.95f) {
    b.normalize(1.f);
    b = each(std::move(b), [=](float x, float, int) { return std::clamp(x * amount, -1.f, 1.f); });
    b.normalize(peak);
    return b;
}

inline Buf eq(Buf b, Biquad::Type type, float freq, float q = 0.7f, float gainDb = 0.f) {
    Biquad f;
    f.set(type, SR, freq, q, gainDb);
    return each(std::move(b), [&](float x, float, int c) { return f.process(x, c); });
}

// Low sample rate and few bits, like an old sampler
inline Buf crush(Buf b, int hold, float bits) {
    const float q = std::pow(2.f, bits - 1.f);
    for (auto* ch : { &b.l, &b.r })
        for (int i = 0; i < b.n(); ++i) (*ch)[size_t(i)] = std::round((*ch)[size_t(i - i % hold)] * q) / q;
    return b;
}

inline Buf add(Buf a, const Buf& b, float gain = 1.f, double at = 0) {
    const int off = int(at * SR);
    if (a.n() < b.n() + off) { a.l.resize(size_t(b.n() + off), 0.f); a.r.resize(size_t(b.n() + off), 0.f); }
    for (int i = 0; i < b.n(); ++i) { a.l[size_t(i + off)] += b.l[size_t(i)] * gain; a.r[size_t(i + off)] += b.r[size_t(i)] * gain; }
    return a;
}

inline Buf reversed(Buf b) {
    std::reverse(b.l.begin(), b.l.end());
    std::reverse(b.r.begin(), b.r.end());
    return b;
}

// Small stereo room (four combs and two all-passes per side)
inline Buf room(Buf b, float seconds, float mix, float damp = 0.35f, double tail = 0.6) {
    b.l.resize(b.l.size() + size_t(tail * SR), 0.f);
    b.r.resize(b.r.size() + size_t(tail * SR), 0.f);
    static const int combs[4] = { 1617, 1789, 1951, 2111 }, passes[2] = { 341, 113 };
    for (int c = 0; c < 2; ++c) {
        auto& x = c ? b.r : b.l;
        std::vector<float> wet(x.size(), 0.f);
        for (int k = 0; k < 4; ++k) {
            const int d = combs[k] + c * 37;
            const float g = std::pow(10.f, -3.f * float(d) / (seconds * SR));
            std::vector<float> line(size_t(d), 0.f);
            float lp = 0;
            for (size_t i = 0; i < x.size(); ++i) {
                float& cell = line[i % size_t(d)];
                lp = cell + (lp - cell) * damp;
                wet[i] += cell * 0.25f;
                cell = x[i] + lp * g;
            }
        }
        for (int d0 : passes) {
            const int d = d0 + c * 11;
            std::vector<float> line(size_t(d), 0.f);
            for (size_t i = 0; i < wet.size(); ++i) {
                float& cell = line[i % size_t(d)];
                const float out = cell - 0.5f * wet[i];
                cell = wet[i] + 0.5f * out;
                wet[i] = out;
            }
        }
        for (size_t i = 0; i < x.size(); ++i) x[i] += wet[i] * mix;
    }
    return b;
}

inline Buf cut(Buf b, double seconds, double fade = 0.01) {
    const size_t n = std::min(b.l.size(), size_t(seconds * SR));
    b.l.resize(n);
    b.r.resize(n);
    b.fadeOut(fade);
    return b;
}

inline Buf level(Buf b, float peak) { b.normalize(peak); return b; }

// ---------------------------------------------------------------------------
// Voices
// ---------------------------------------------------------------------------
// The 808 cowbell: two detuned squares through a band-pass (phonk melodies)
inline Buf cowbell(float f1 = 540.f, float f2 = 800.f, float decay = 9.f, double len = 0.6) {
    Buf b(len);
    Osc a, c;
    float t1 = 0, t2 = 0;
    Biquad bp;
    bp.set(Biquad::BandPass, SR, (f1 + f2) * 1.9f, 0.6f);
    for (int i = 0; i < b.n(); ++i) {
        const float t = b.t(i);
        const float env = 0.6f * std::exp(-t * 45.f) + 0.4f * std::exp(-t * decay);
        b.set(i, std::tanh(bp.process(a.next(1, f1 / SR, t1) + c.next(1, f2 / SR, t2)) * env * 2.f));
    }
    b.normalize(0.85f);
    return b;
}

// Amapiano log drum: a round, saturated bass drum with a fast pitch drop
inline Buf logDrum(float key, float decay = 4.5f, float grit = 2.6f, double len = 1.0) {
    Buf b(len);
    double ph = 0, ph2 = 0;
    const float f = midiToHz(key);
    for (int i = 0; i < b.n(); ++i) {
        const float t = b.t(i);
        const float bend = 1.f + 1.6f * std::exp(-t * 55.f);
        ph += f * bend / SR;
        ph2 += f * 2.f * bend / SR;
        const float mod = std::sin(float(ph2) * TWO_PI) * 0.35f * std::exp(-t * 14.f);
        const float knock = std::sin(float(ph) * TWO_PI * 5.f) * 0.25f * std::exp(-t * 90.f);
        b.set(i, std::tanh((std::sin((float(ph) + mod) * TWO_PI) + knock) * grit * std::exp(-t * decay)) * (1.f - std::exp(-t * 900.f)));
    }
    b.normalize(0.9f);
    return b;
}

// Reese: detuned saws beating against each other (drum & bass, garage, dubstep)
inline Buf reese(float key, double len = 2.0, float cutoff = 700.f, float detune = 0.18f, float grit = 1.8f) {
    Buf b(len);
    Osc o[4];
    float tri[4] = {};
    Svf f[2];
    double sub = 0;
    for (int i = 0; i < b.n(); ++i) {
        const float t = b.t(i);
        if ((i & 31) == 0) for (auto& x : f) x.set(SR, cutoff * (0.75f + 0.25f * std::sin(t * 3.1f)), 0.25f);
        float s[4];
        for (int k = 0; k < 4; ++k) s[k] = o[k].next(0, midiToHz(key + detune * (float(k) - 1.5f)) / SR, tri[k]);
        sub += midiToHz(key) / SR;
        const float low = std::sin(float(sub) * TWO_PI) * 0.8f;
        b.l[size_t(i)] = std::tanh((f[0].process(s[0] + s[2]) + low) * grit);
        b.r[size_t(i)] = std::tanh((f[1].process(s[1] + s[3]) + low) * grit);
    }
    b.fadeIn(0.004);
    b.fadeOut(0.08);
    b.normalize(0.65f);
    return b;
}

// Bass wobble: FM growl through a filter that opens rateHz times per second
inline Buf growl(float key, float rateHz, double len = 1.5, float index = 3.f) {
    Buf b(len);
    double c = 0, m = 0;
    Svf f;
    const float hz = midiToHz(key);
    for (int i = 0; i < b.n(); ++i) {
        const float t = b.t(i);
        const float lfo = 0.5f - 0.5f * std::cos(t * rateHz * TWO_PI);
        c += hz / SR;
        m += hz * 2.f / SR;
        if ((i & 15) == 0) f.set(SR, 250.f + 4200.f * lfo * lfo, 0.55f);
        const float x = std::sin(float(c) * TWO_PI + std::sin(float(m) * TWO_PI) * index * (0.3f + lfo));
        b.set(i, std::tanh(f.process(std::tanh(x * 4.f)) * 2.2f + std::sin(float(c) * TWO_PI) * 0.7f));
    }
    b.fadeIn(0.003);
    b.fadeOut(0.05);
    b.normalize(0.6f);
    return b;
}

// Chord stab from detuned saws (house, rave, trance, synthwave)
inline Buf stab(std::vector<float> keys, float cutoff, float decay, double len, int voices = 5, float resonance = 0.2f) {
    Buf b(len);
    struct V { Osc o; float tri = 0, key = 60; int side = 0; };
    std::vector<V> v;
    Rng rng;
    for (float k : keys)
        for (int u = 0; u < voices; ++u) {
            V x;
            x.key = k + (float(u) - float(voices - 1) * 0.5f) * 0.09f;
            x.side = u & 1;
            x.o.phase = 0.5 + 0.5 * double(rng.next());
            v.push_back(x);
        }
    Svf f[2];
    for (int i = 0; i < b.n(); ++i) {
        const float t = b.t(i), env = std::exp(-t * decay);
        if ((i & 15) == 0) for (auto& x : f) x.set(SR, 200.f + cutoff * env, resonance);
        float s[2] = {};
        for (auto& x : v) s[x.side] += x.o.next(0, midiToHz(x.key) / SR, x.tri);
        b.l[size_t(i)] = f[0].process(s[0] + s[1] * 0.4f) * env;
        b.r[size_t(i)] = f[1].process(s[1] + s[0] * 0.4f) * env;
    }
    b.fadeIn(0.002);
    b.normalize(0.8f);
    return b;
}

// Organ / FM stab with a short click (deep house, UK garage)
inline Buf organ(std::vector<float> keys, float decay = 6.f, double len = 0.6) {
    Buf b(len);
    std::vector<double> ph(keys.size() * 3, 0.0);
    for (int i = 0; i < b.n(); ++i) {
        const float t = b.t(i);
        float x = 0;
        for (size_t k = 0; k < keys.size(); ++k) {
            const float hz = midiToHz(keys[k]);
            static const float ratio[3] = { 1.f, 2.f, 3.f }, amp[3] = { 1.f, 0.6f, 0.35f };
            for (size_t h = 0; h < 3; ++h) {
                ph[k * 3 + h] += hz * ratio[h] / SR;
                x += std::sin(float(ph[k * 3 + h]) * TWO_PI) * amp[h] * std::exp(-t * decay * float(h + 1) * 0.6f);
            }
        }
        b.set(i, std::tanh(x * 0.6f) * (1.f - std::exp(-t * 1500.f)));
    }
    b.normalize(0.8f);
    return b;
}

// Vowel-like voice chop from a glottal pulse through formant filters
inline Buf vox(float key, std::array<float, 3> formants, double len = 0.5, float bend = 0.f) {
    Buf b(len);
    Osc o[2];
    float tri[2] = {};
    Biquad f[3];
    for (int k = 0; k < 3; ++k) f[k].set(Biquad::BandPass, SR, formants[size_t(k)], 7.f + 3.f * float(k));
    Rng rng;
    for (int i = 0; i < b.n(); ++i) {
        const float t = b.t(i);
        const float vib = 0.18f * std::sin(t * 34.f) * std::min(1.f, t * 4.f);
        const float k = key + vib + bend * std::exp(-t * 16.f);
        const float src = o[0].next(0, midiToHz(k) / SR, tri[0]) + o[1].next(0, midiToHz(k + 0.07f) / SR, tri[1]) + rng.next() * 0.06f;
        float x = 0;
        static const float amp[3] = { 1.f, 0.65f, 0.3f };
        for (int q = 0; q < 3; ++q) x += f[q].process(src) * amp[q];
        b.set(i, x * (1.f - std::exp(-t * 160.f)));
    }
    b.fadeOut(len * 0.35);
    b.normalize(0.8f);
    return b;
}
inline constexpr std::array<float, 3> kAh { 800, 1150, 2900 }, kOh { 450, 800, 2830 }, kEh { 400, 1700, 2600 }, kOoh { 325, 700, 2530 };

// Conga / bongo / talking drum: a pitched membrane with a slap
inline Buf hand(float hz, float decay, float slap, float bend = 0.25f, double len = 0.5) {
    Buf b(len);
    Rng rng;
    Biquad bp;
    bp.set(Biquad::BandPass, SR, hz * 6.f, 1.2f);
    double p1 = 0, p2 = 0;
    for (int i = 0; i < b.n(); ++i) {
        const float t = b.t(i);
        const float f = hz * (1.f + bend * std::exp(-t * 35.f));
        p1 += f / SR;
        p2 += f * 1.59f / SR;
        const float tone = std::sin(float(p1) * TWO_PI) * std::exp(-t * decay) + std::sin(float(p2) * TWO_PI) * 0.4f * std::exp(-t * decay * 2.2f);
        b.set(i, std::tanh(tone + bp.process(rng.next()) * slap * std::exp(-t * 90.f) * 2.f));
    }
    b.normalize(0.85f);
    return b;
}

// Timbale / wood / metal click: inharmonic partials
inline Buf metal(float hz, float decay, float bright = 0.5f, double len = 0.6) {
    Buf b(len);
    static const float ratio[5] = { 1.f, 1.52f, 2.31f, 3.14f, 4.27f };
    double ph[5] = {};
    for (int i = 0; i < b.n(); ++i) {
        const float t = b.t(i);
        float x = 0;
        for (int k = 0; k < 5; ++k) {
            ph[k] += hz * ratio[k] / SR;
            x += std::sin(float(ph[k]) * TWO_PI) * std::pow(bright, float(k)) * std::exp(-t * decay * (1.f + 0.5f * float(k)));
        }
        b.set(i, std::tanh(x * 1.3f));
    }
    b.normalize(0.8f);
    return b;
}

// Snare with separate body, wires and crack: covers most genres
struct SnareShape { float tone = 190, drop = 90, body = 0.9f, bodyDecay = 20, noise = 1.f, noiseDecay = 15, bright = 5200, crack = 0.5f; double len = 0.4; };
inline Buf snare2(const SnareShape& s) {
    Buf b(s.len);
    Rng rng;
    Biquad bp[2], hp;
    bp[0].set(Biquad::HighPass, SR, s.bright * 0.35f, 0.7f);
    bp[1].set(Biquad::Peak, SR, s.bright, 0.9f, 7.f);
    hp.set(Biquad::HighPass, SR, 110, 0.7f);
    double p1 = 0, p2 = 0;
    for (int i = 0; i < b.n(); ++i) {
        const float t = b.t(i);
        const float f = s.tone + s.drop * std::exp(-t * 60.f);
        p1 += f / SR;
        p2 += f * 1.78f / SR;
        const float body = (std::sin(float(p1) * TWO_PI) + 0.5f * std::sin(float(p2) * TWO_PI)) * std::exp(-t * s.bodyDecay) * s.body;
        const float env = std::exp(-t * s.noiseDecay) + s.crack * 2.f * std::exp(-t * 160.f);
        for (int c = 0; c < 2; ++c) {
            const float n = bp[1].process(bp[0].process(rng.next(), c), c) * env * s.noise * 0.7f;
            (c ? b.r : b.l)[size_t(i)] = hp.process(std::tanh((body + n) * 1.3f), c);
        }
    }
    b.normalize(0.9f);
    return b;
}

// Noise sweep down, for the first beat of a drop
inline Buf downlifter(double len = 3.0) { return reversed(riser(len)); }

// ---------------------------------------------------------------------------
// Drum loops: rows of steps ("x...x..." — X accent, x hit, o soft, . rest), one bar or more
// ---------------------------------------------------------------------------
struct Row { Buf sound; std::string steps; float gain = 0.8f; float pan = 0.f; };
inline Buf loop(double bpm, std::vector<Row> rows, float swing = 0.f, int stepsPerBeat = 4) {
    const double step = 60.0 / bpm / stepsPerBeat;
    size_t count = 0;
    for (auto& r : rows) {
        r.steps.erase(std::remove(r.steps.begin(), r.steps.end(), ' '), r.steps.end());
        count = std::max(count, r.steps.size());
    }
    Buf b(step * double(count));
    for (const auto& r : rows) {
        float pl, pr;
        panGains(r.pan, pl, pr);
        for (size_t s = 0; s < count; ++s) {
            const char c = r.steps[s % r.steps.size()];
            if (c != 'X' && c != 'x' && c != 'o') continue;
            const float g = r.gain * (c == 'X' ? 1.f : c == 'x' ? 0.78f : 0.42f);
            const int at = int((double(s) + (s % 2 ? swing * 0.5 : 0.0)) * step * SR);
            // hits that ring past the end wrap to the start, so the loop is seamless
            for (int i = 0; i < r.sound.n(); ++i) {
                const size_t p = size_t((at + i) % b.n());
                b.l[p] += r.sound.l[size_t(i)] * g * pl;
                b.r[p] += r.sound.r[size_t(i)] * g * pr;
            }
        }
    }
    for (auto* ch : { &b.l, &b.r }) for (float& x : *ch) x = std::tanh(x * 0.9f);
    b.normalize(0.9f);
    return b;
}

} // namespace halfstar::soundgen
