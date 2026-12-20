// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
//
// halfstar-soundgen — renders the built-in sound libraries.
//
// Every sound in the Halfstar sound libraries is synthesized from code at build
// time: no sample is copied from anywhere, so the libraries are 100% original
// and covered by the project's license.
//
//   halfstar-soundgen <library> <output folder>
//   libraries: hiphop, electronic, pop, lofi, ambient
#include "halfstar/kit/Dsp.h"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

using namespace halfstar::dsp;
namespace fs = std::filesystem;

namespace {

constexpr int SR = 48000;

struct Buf {
    std::vector<float> l, r;
    explicit Buf(double seconds) : l(size_t(seconds * SR), 0.f), r(size_t(seconds * SR), 0.f) {}
    int n() const { return int(l.size()); }
    float t(int i) const { return float(i) / SR; }
    void set(int i, float v) { l[size_t(i)] = r[size_t(i)] = v; }
    void normalize(float peak = 0.9f) {
        float m = 1e-6f;
        for (int i = 0; i < n(); ++i) m = std::max(m, std::max(std::abs(l[size_t(i)]), std::abs(r[size_t(i)])));
        for (int i = 0; i < n(); ++i) { l[size_t(i)] *= peak / m; r[size_t(i)] *= peak / m; }
    }
    void fadeOut(double seconds = 0.005) {
        const int f = int(seconds * SR);
        for (int i = 0; i < f && i < n(); ++i) {
            const float g = float(i) / float(f);
            l[size_t(n() - 1 - i)] *= g;
            r[size_t(n() - 1 - i)] *= g;
        }
    }
    void fadeIn(double seconds) {
        const int f = int(seconds * SR);
        for (int i = 0; i < f && i < n(); ++i) { const float g = float(i) / float(f); l[size_t(i)] *= g; r[size_t(i)] *= g; }
    }
};

// 24-bit PCM stereo WAV
bool writeWav(const fs::path& path, const Buf& b) {
    FILE* f = std::fopen(path.string().c_str(), "wb");
    if (!f) return false;
    const uint32_t frames = uint32_t(b.n()), dataSize = frames * 6;
    auto u32 = [f](uint32_t v) { std::fwrite(&v, 4, 1, f); };
    auto u16 = [f](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    std::fwrite("RIFF", 1, 4, f); u32(36 + dataSize); std::fwrite("WAVE", 1, 4, f);
    std::fwrite("fmt ", 1, 4, f); u32(16); u16(1); u16(2); u32(SR); u32(SR * 6); u16(6); u16(24);
    std::fwrite("data", 1, 4, f); u32(dataSize);
    std::vector<unsigned char> out(static_cast<size_t>(dataSize));
    size_t o = 0;
    for (uint32_t i = 0; i < frames; ++i)
        for (float s : { b.l[i], b.r[i] }) {
            const int32_t v = int32_t(std::lround(std::clamp(s, -1.f, 1.f) * 8388607.f));
            out[o++] = uint8_t(v & 0xff); out[o++] = uint8_t((v >> 8) & 0xff); out[o++] = uint8_t((v >> 16) & 0xff);
        }
    std::fwrite(out.data(), 1, out.size(), f);
    std::fclose(f);
    return true;
}

// ---------------------------------------------------------------------------
// Drums
// ---------------------------------------------------------------------------
struct KickShape { float base = 45, sweep = 190, sweepRate = 28, decay = 5.5f, click = 0.5f, drive = 1.8f; double len = 0.7; };

Buf kick(const KickShape& k) {
    Buf b(k.len);
    double ph = 0;
    Rng rng;
    for (int i = 0; i < b.n(); ++i) {
        const float t = b.t(i);
        ph += (k.base + k.sweep * std::exp(-t * k.sweepRate)) / SR;
        const float body = std::sin(float(ph) * TWO_PI) * std::exp(-t * k.decay);
        const float click = rng.next() * std::exp(-t * 600.f) * k.click;
        b.set(i, std::tanh((body + click) * k.drive));
    }
    b.normalize();
    return b;
}

Buf snare(float tone = 185.f, float noiseDecay = 14.f, float bodyAmt = 0.8f, double len = 0.45) {
    Buf b(len);
    Rng rng;
    Biquad bp; bp.set(Biquad::BandPass, SR, 4500, 0.7f);
    double ph = 0;
    for (int i = 0; i < b.n(); ++i) {
        const float t = b.t(i);
        ph += (tone + 60.f * std::exp(-t * 40.f)) / SR;
        const float body = std::sin(float(ph) * TWO_PI) * std::exp(-t * 22.f);
        const float noise = bp.process(rng.next()) * std::exp(-t * noiseDecay) * 2.5f;
        b.set(i, std::tanh(body * bodyAmt + noise));
    }
    b.normalize(0.85f);
    return b;
}

Buf clap(float freq = 1300.f, float tail = 18.f, double len = 0.5) {
    Buf b(len);
    Rng rng;
    Biquad bp; bp.set(Biquad::BandPass, SR, freq, 1.2f);
    Biquad hp; hp.set(Biquad::HighPass, SR, 600, 0.7f);
    const float bursts[] = { 0.f, 0.011f, 0.023f, 0.034f };
    for (int i = 0; i < b.n(); ++i) {
        const float t = b.t(i);
        float env = 0;
        for (float s : bursts) if (t >= s) env = std::max(env, std::exp(-(t - s) * (s == bursts[3] ? tail : 160.f)));
        const float x = hp.process(bp.process(rng.next())) * env * 3.f;
        b.l[size_t(i)] = x;
        b.r[size_t(i)] = x * 0.9f + (i > 30 ? b.l[size_t(i - 30)] * 0.1f : 0.f);
    }
    b.normalize(0.85f);
    return b;
}

Buf hat(double len, float decay, float cutoff = 7000.f, float metal = 0.15f) {
    Buf b(len);
    const float ratios[] = { 2.f, 3.f, 4.16f, 5.43f, 6.79f, 8.21f };
    double ph[6] = {};
    Biquad hp; hp.set(Biquad::HighPass, SR, cutoff, 0.7f);
    Biquad hp2; hp2.set(Biquad::HighPass, SR, cutoff, 0.7f);
    Rng rng;
    for (int i = 0; i < b.n(); ++i) {
        const float t = b.t(i);
        float x = 0;
        for (int k = 0; k < 6; ++k) { ph[k] += 40.f * ratios[k] * 8.f / SR; x += (std::fmod(ph[k], 1.0) < 0.5 ? 1.f : -1.f); }
        x = x * metal + rng.next() * 0.5f;
        b.set(i, hp2.process(hp.process(x)) * std::exp(-t * decay));
    }
    b.normalize(0.8f);
    return b;
}

Buf ride() {
    Buf b(2.0);
    const float ratios[] = { 1.f, 1.47f, 2.09f, 2.56f, 3.12f, 4.08f };
    double ph[6] = {};
    Biquad hp; hp.set(Biquad::HighPass, SR, 3500, 0.7f);
    Rng rng;
    for (int i = 0; i < b.n(); ++i) {
        const float t = b.t(i);
        float x = 0;
        for (int k = 0; k < 6; ++k) { ph[k] += 520.f * ratios[k] / SR; x += std::sin(float(ph[k]) * TWO_PI); }
        x = x * 0.12f + rng.next() * 0.25f * std::exp(-t * 30.f);
        b.set(i, hp.process(x) * (std::exp(-t * 2.4f) * 0.7f + std::exp(-t * 25.f) * 0.3f));
    }
    b.normalize(0.7f);
    return b;
}

Buf rim(float f1 = 1700.f, float f2 = 520.f) {
    Buf b(0.15);
    double ph1 = 0, ph2 = 0;
    for (int i = 0; i < b.n(); ++i) {
        const float t = b.t(i);
        ph1 += f1 / SR; ph2 += f2 / SR;
        b.set(i, std::tanh((std::sin(float(ph1) * TWO_PI) * 0.6f + std::sin(float(ph2) * TWO_PI)) * std::exp(-t * 70.f) * 2.f));
    }
    b.normalize(0.8f);
    return b;
}

Buf tonal(float start, float end, float rate, float decay, double len) {
    Buf b(len);
    double ph = 0;
    for (int i = 0; i < b.n(); ++i) {
        const float t = b.t(i);
        ph += (end + (start - end) * std::exp(-t * rate)) / SR;
        b.set(i, std::sin(float(ph) * TWO_PI) * std::exp(-t * decay));
    }
    b.normalize(0.8f);
    return b;
}

Buf shaker(double len = 0.18, float cutoff = 6000.f) {
    Buf b(len);
    Rng rng;
    Biquad bp; bp.set(Biquad::BandPass, SR, cutoff, 1.5f);
    for (int i = 0; i < b.n(); ++i) {
        const float t = b.t(i);
        const float env = (1.f - std::exp(-t * 120.f)) * std::exp(-t * 28.f);
        b.set(i, bp.process(rng.next()) * env);
    }
    b.normalize(0.7f);
    return b;
}

Buf tambourine() {
    Buf b(0.35);
    Rng rng;
    Biquad hp; hp.set(Biquad::HighPass, SR, 5000, 0.8f);
    double ph[3] = {};
    const float jingles[] = { 5200.f, 6900.f, 8300.f };
    for (int i = 0; i < b.n(); ++i) {
        const float t = b.t(i);
        float x = rng.next() * 0.6f;
        for (int k = 0; k < 3; ++k) { ph[k] += jingles[k] / SR; x += std::sin(float(ph[k]) * TWO_PI) * 0.25f; }
        b.set(i, hp.process(x) * std::exp(-t * 14.f));
    }
    b.normalize(0.7f);
    return b;
}

Buf snap() {
    Buf b(0.25);
    Rng rng;
    Biquad bp; bp.set(Biquad::BandPass, SR, 2800, 2.f);
    for (int i = 0; i < b.n(); ++i) b.set(i, bp.process(rng.next()) * std::exp(-b.t(i) * 45.f) * 3.f);
    b.normalize(0.8f);
    return b;
}

Buf crash(float decay = 2.2f, double len = 2.2) {
    Buf b(len);
    Rng rng;
    Biquad hp; hp.set(Biquad::HighPass, SR, 4500, 0.6f);
    Biquad pk; pk.set(Biquad::Peak, SR, 9000, 1.f, 6.f);
    for (int i = 0; i < b.n(); ++i) {
        const float t = b.t(i);
        const float env = std::exp(-t * decay) * (1.f - std::exp(-t * 900.f));
        b.l[size_t(i)] = pk.process(hp.process(rng.next()), 0) * env;
        b.r[size_t(i)] = pk.process(hp.process(rng.next(), 1), 1) * env;
    }
    b.normalize(0.7f);
    return b;
}

Buf bass808(float drive = 2.f, float decay = 1.6f) {
    Buf b(2.0);
    double ph = 0;
    for (int i = 0; i < b.n(); ++i) {
        const float t = b.t(i);
        ph += midiToHz(36) * std::pow(2.f, 8.f / 12.f * std::exp(-t * 30.f)) / SR;
        b.set(i, std::tanh(std::sin(float(ph) * TWO_PI) * drive) * std::exp(-t * decay));
    }
    b.normalize(0.9f);
    return b;
}

// ---------------------------------------------------------------------------
// Processing
// ---------------------------------------------------------------------------
// Dusty tape/sampler character: low-pass, 12-bit, soft saturation, noise floor
Buf lofi(Buf b, float cutoff = 4200.f) {
    Biquad lp; lp.set(Biquad::LowPass, SR, cutoff, 0.6f);
    Biquad hp; hp.set(Biquad::HighPass, SR, 45, 0.7f);
    Rng rng;
    const float q = 2048.f;
    for (int i = 0; i < b.n(); ++i)
        for (int c = 0; c < 2; ++c) {
            float& s = c == 0 ? b.l[size_t(i)] : b.r[size_t(i)];
            float x = hp.process(lp.process(s, c), c);
            x = std::round(std::tanh(x * 1.4f) * q) / q;
            s = x + rng.next() * 0.003f;
        }
    b.normalize(0.85f);
    return b;
}

Buf vinyl() {
    Buf b(4.0);
    Rng rng;
    Biquad lp; lp.set(Biquad::LowPass, SR, 3000, 0.7f);
    Biquad bp; bp.set(Biquad::BandPass, SR, 2500, 3.f);
    for (int i = 0; i < b.n(); ++i) {
        float hiss = lp.process(rng.next()) * 0.05f;
        const float r = rng.next();
        if (r > 0.9993f) hiss += bp.process(1.f) * 1.5f; // pops
        else hiss += bp.process(0.f) * 1.5f;
        if (std::abs(r) > 0.99f) hiss += rng.next() * 0.08f; // crackle
        b.l[size_t(i)] = hiss;
        b.r[size_t(i)] = hiss * 0.92f + rng.next() * 0.004f;
    }
    b.normalize(0.5f);
    // seamless loop: crossfade the end into the start
    const int xf = SR / 10;
    for (int i = 0; i < xf; ++i) {
        const float g = float(i) / float(xf);
        for (auto* ch : { &b.l, &b.r }) (*ch)[size_t(i)] = (*ch)[size_t(i)] * g + (*ch)[size_t(b.n() - xf + i)] * (1 - g);
    }
    b.l.resize(size_t(b.n() - xf)); b.r.resize(b.l.size());
    return b;
}

// ---------------------------------------------------------------------------
// Textures (ambient)
// ---------------------------------------------------------------------------
Buf drone(float key, double len, float bright) {
    Buf b(len);
    Osc osc[6];
    float tri[6] = {};
    const float detune[6] = { -0.11f, -0.05f, 0.f, 0.04f, 0.09f, 12.f };
    Svf f[2];
    Rng rng;
    for (int i = 0; i < b.n(); ++i) {
        const float t = b.t(i);
        if ((i & 63) == 0) {
            const float cut = 300.f + bright * 1800.f * (0.5f + 0.5f * std::sin(t * 0.7f));
            f[0].set(float(SR), cut, 0.2f); f[1].set(float(SR), cut * 1.1f, 0.2f);
        }
        float l = 0, r = 0;
        for (int k = 0; k < 6; ++k) {
            const float s = osc[k].next(0, midiToHz(key + detune[k]) / SR, tri[k]);
            (k % 2 ? l : r) += s;
        }
        l += rng.next() * 0.02f; r += rng.next() * 0.02f;
        b.l[size_t(i)] = f[0].process(l);
        b.r[size_t(i)] = f[1].process(r);
    }
    b.fadeIn(1.2);
    b.fadeOut(1.5);
    b.normalize(0.7f);
    return b;
}

Buf air(double len) {
    Buf b(len);
    Rng rng;
    Svf f[2];
    for (int i = 0; i < b.n(); ++i) {
        const float t = b.t(i);
        if ((i & 63) == 0) {
            const float cut = 1200.f + 2500.f * (0.5f + 0.5f * std::sin(t * 0.45f));
            f[0].set(float(SR), cut, 0.5f); f[1].set(float(SR), cut * 0.8f, 0.5f);
        }
        b.l[size_t(i)] = f[0].process(rng.next(), 2);
        b.r[size_t(i)] = f[1].process(rng.next(), 2);
    }
    b.fadeIn(1.0);
    b.fadeOut(1.0);
    b.normalize(0.6f);
    return b;
}

Buf riser(double len = 4.0) {
    Buf b(len);
    Rng rng;
    Svf f[2];
    double ph = 0;
    for (int i = 0; i < b.n(); ++i) {
        const float t = b.t(i), k = t / float(len);
        if ((i & 31) == 0) { f[0].set(float(SR), 300.f + 9000.f * k * k, 0.6f); f[1].set(float(SR), 320.f + 9000.f * k * k, 0.6f); }
        ph += (200.f + 1400.f * k * k) / SR;
        const float tone = std::sin(float(ph) * TWO_PI) * 0.25f;
        const float g = k * k;
        b.l[size_t(i)] = (f[0].process(rng.next(), 2) + tone) * g;
        b.r[size_t(i)] = (f[1].process(rng.next(), 2) + tone) * g;
    }
    b.fadeOut(0.02);
    b.normalize(0.8f);
    return b;
}

Buf impact() {
    Buf b(3.0);
    Rng rng;
    Biquad lp; lp.set(Biquad::LowPass, SR, 2500, 0.7f);
    double ph = 0;
    for (int i = 0; i < b.n(); ++i) {
        const float t = b.t(i);
        ph += (38.f + 80.f * std::exp(-t * 8.f)) / SR;
        const float boom = std::sin(float(ph) * TWO_PI) * std::exp(-t * 1.4f);
        const float noise = lp.process(rng.next()) * std::exp(-t * 3.f) * 0.6f;
        b.set(i, std::tanh((boom + noise) * 1.5f));
    }
    b.normalize(0.9f);
    return b;
}

Buf bell(float key) {
    Buf b(3.0);
    const float ratios[] = { 1.f, 2.76f, 5.4f, 8.93f };
    const float amps[] = { 1.f, 0.5f, 0.25f, 0.12f };
    const float decays[] = { 1.2f, 2.f, 3.5f, 5.f };
    double ph[4] = {};
    for (int i = 0; i < b.n(); ++i) {
        const float t = b.t(i);
        float x = 0;
        for (int k = 0; k < 4; ++k) { ph[k] += midiToHz(key) * ratios[k] / SR; x += std::sin(float(ph[k]) * TWO_PI) * amps[k] * std::exp(-t * decays[k]); }
        b.l[size_t(i)] = x;
        b.r[size_t(i)] = x * 0.95f;
    }
    b.normalize(0.7f);
    return b;
}

Buf rain() {
    Buf b(6.0);
    Rng rng;
    Biquad lp; lp.set(Biquad::LowPass, SR, 5000, 0.7f);
    Biquad hp; hp.set(Biquad::HighPass, SR, 400, 0.7f);
    for (int i = 0; i < b.n(); ++i) {
        float x = hp.process(lp.process(rng.next())) * 0.15f;
        if (rng.next() > 0.995f) x += rng.next() * 0.5f; // drops
        b.l[size_t(i)] = x;
        b.r[size_t(i)] = hp.process(lp.process(rng.next(), 1), 1) * 0.15f;
    }
    b.normalize(0.5f);
    return b;
}

using Sound = std::pair<std::string, std::function<Buf()>>;

std::vector<Sound> library(const std::string& name) {
    if (name == "hiphop") return {
        { "Kick.wav", [] { return kick({}); } },
        { "Kick Hard.wav", [] { return kick({ 50, 220, 35, 7.f, 0.8f, 3.f, 0.5 }); } },
        { "Snare.wav", [] { return snare(); } },
        { "Clap.wav", [] { return clap(); } },
        { "Closed Hat.wav", [] { return hat(0.12, 55.f); } },
        { "Open Hat.wav", [] { return hat(0.6, 7.f); } },
        { "Rim.wav", [] { return rim(); } },
        { "Perc.wav", [] { return tonal(720, 420, 60, 18, 0.3); } },
        { "Snap.wav", snap },
        { "Crash.wav", [] { return crash(); } },
        { "808 (C).wav", [] { return bass808(); } },
        { "808 Distorted (C).wav", [] { return bass808(5.f, 1.2f); } },
    };
    if (name == "electronic") return {
        { "Kick.wav", [] { return kick({ 50, 160, 45, 9.f, 0.35f, 1.4f, 0.5 }); } },
        { "Kick Long.wav", [] { return kick({ 44, 140, 30, 3.5f, 0.25f, 1.6f, 1.0 }); } },
        { "Clap.wav", [] { return clap(1100.f, 9.f, 0.7); } },
        { "Snare.wav", [] { return snare(210.f, 18.f, 0.5f, 0.35); } },
        { "Closed Hat.wav", [] { return hat(0.08, 80.f, 9000.f, 0.25f); } },
        { "Open Hat.wav", [] { return hat(0.45, 9.f, 8500.f, 0.25f); } },
        { "Ride.wav", ride },
        { "Shaker.wav", [] { return shaker(0.12, 7500.f); } },
        { "Rimshot.wav", [] { return rim(2100.f, 680.f); } },
        { "Tom.wav", [] { return tonal(220, 120, 18, 9, 0.6); } },
        { "Crash.wav", [] { return crash(1.6f, 2.4); } },
    };
    if (name == "pop") return {
        { "Kick.wav", [] { return kick({ 52, 150, 32, 8.f, 0.4f, 1.3f, 0.45 }); } },
        { "Snare.wav", [] { return snare(200.f, 11.f, 1.1f, 0.5); } },
        { "Clap.wav", [] { return clap(1500.f, 14.f); } },
        { "Snap.wav", snap },
        { "Closed Hat.wav", [] { return hat(0.1, 60.f, 7500.f); } },
        { "Open Hat.wav", [] { return hat(0.5, 8.f, 7500.f); } },
        { "Tambourine.wav", tambourine },
        { "Shaker.wav", [] { return shaker(); } },
        { "Crash.wav", [] { return crash(1.8f, 2.4); } },
        { "Sub Bass (C).wav", [] { return bass808(1.2f, 1.0f); } },
    };
    if (name == "lofi") return {
        { "Kick.wav", [] { return lofi(kick({ 48, 120, 25, 7.f, 0.2f, 1.6f, 0.5 }), 3000.f); } },
        { "Snare.wav", [] { return lofi(snare(190.f, 16.f, 0.9f, 0.4)); } },
        { "Rim.wav", [] { return lofi(rim()); } },
        { "Closed Hat.wav", [] { return lofi(hat(0.1, 60.f), 6500.f); } },
        { "Open Hat.wav", [] { return lofi(hat(0.4, 10.f), 6500.f); } },
        { "Shaker.wav", [] { return lofi(shaker(), 6000.f); } },
        { "Perc.wav", [] { return lofi(tonal(600, 380, 50, 20, 0.3)); } },
        { "Vinyl Crackle (loop).wav", vinyl },
    };
    if (name == "ambient") return {
        { "Drone (C).wav", [] { return drone(48, 8.0, 0.4f); } },
        { "Dark Drone (A).wav", [] { return drone(45, 8.0, 0.15f); } },
        { "Pad (C).wav", [] { return drone(60, 5.0, 0.8f); } },
        { "Air.wav", [] { return air(8.0); } },
        { "Rain (loop).wav", rain },
        { "Riser.wav", [] { return riser(); } },
        { "Impact.wav", impact },
        { "Bell (C).wav", [] { return bell(72); } },
    };
    return {};
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr, "usage: halfstar-soundgen <hiphop|electronic|pop|lofi|ambient> <output folder>\n");
        return 2;
    }
    const auto sounds = library(argv[1]);
    if (sounds.empty()) { std::fprintf(stderr, "unknown library: %s\n", argv[1]); return 2; }
    const fs::path out = fs::u8path(argv[2]);
    std::error_code ec;
    fs::create_directories(out, ec);
    for (const auto& [file, gen] : sounds) {
        Buf b = gen();
        b.fadeOut();
        if (!writeWav(out / fs::u8path(file), b)) { std::fprintf(stderr, "cannot write %s\n", file.c_str()); return 1; }
    }
    return 0;
}
