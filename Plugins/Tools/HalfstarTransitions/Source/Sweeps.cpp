#include "Sweeps.h"
#include "halfstar/kit/Convolver.h"
#include "halfstar/kit/Dsp.h"

#include <algorithm>
#include <cmath>

namespace halfstar::sweeps {

namespace {

// As loud as is wanted, with ends that do not click
void finish(Stereo& s, float peak, float sampleRate, double fadeIn, double fadeOut) {
    float loudest = 1e-9f;
    for (size_t i = 0; i < s.left.size(); ++i) loudest = std::max({ loudest, std::abs(s.left[i]), std::abs(s.right[i]) });
    const size_t n = s.left.size(), in = std::min(n / 2, size_t(fadeIn * sampleRate)), out = std::min(n / 2, size_t(fadeOut * sampleRate));
    for (size_t i = 0; i < n; ++i) {
        float g = peak / loudest;
        if (i < in) g *= float(i) / float(in);
        if (n - 1 - i < out) g *= float(n - 1 - i) / float(out);
        s.left[i] *= g;
        s.right[i] *= g;
    }
}

} // namespace

Stereo make(Kind kind, double seconds, float sr, int key) {
    const size_t n = size_t(std::max(1.0, seconds * sr));
    Stereo s { std::vector<float>(n), std::vector<float>(n) };
    dsp::Rng noise[2] { { 0x2545f491u }, { 0x6c078965u } };
    constexpr int EVERY = 16;       // samples between two moves of a filter
    switch (kind) {
    case Kind::Rise: {
        dsp::Svf band[2], low[2];
        for (size_t i = 0; i < n; ++i) {
            const float x = float(i) / float(n);
            if (i % EVERY == 0) for (int c = 0; c < 2; ++c) {
                band[c].set(sr, 250.f * std::pow(36.f, x), 0.55f);
                low[c].set(sr, 120.f + 900.f * x, 0.f);
            }
            const float a = noise[0].next(), b = noise[1].next(), wide = 0.25f + 0.75f * x;     // it opens as it climbs
            const float level = 0.03f + 0.97f * x * x;
            s.left[i] = low[0].process(band[0].process(a, 2) + 0.12f * a * x, 1) * level;
            const float r = a * (1 - wide) + b * wide;
            s.right[i] = low[1].process(band[1].process(r, 2) + 0.12f * r * x, 1) * level;
        }
        finish(s, 0.5f, sr, 0.01, 0.004);
        break;
    }
    case Kind::Tone: {
        constexpr int VOICES = 5;
        dsp::Osc saw[2][VOICES];
        dsp::Svf open[2];
        for (int c = 0; c < 2; ++c) for (int v = 0; v < VOICES; ++v) saw[c][v].phase = std::fmod(0.37 * (v + 1) + 0.21 * c, 1.0);
        const float target = dsp::midiToHz(float(key));
        float unused = 0;
        for (size_t i = 0; i < n; ++i) {
            const float x = float(i) / float(n);
            if (i % EVERY == 0) for (auto& f : open) f.set(sr, 350.f * std::pow(36.f, x), 0.35f);
            // Two octaves, faster at the end, and there for the last moment
            const float hz = target * std::pow(2.f, -2.f * (1.f - std::pow(std::min(1.f, x * 1.02f), 1.6f)));
            for (int c = 0; c < 2; ++c) {
                float v = 0;
                for (int k = 0; k < VOICES; ++k) v += saw[c][k].next(0, double(hz * (1.f + 0.004f * float(k - VOICES / 2) * (c ? 1.2f : 1.f)) / sr), unused);
                (c ? s.right : s.left)[i] = open[c].process(v) * (0.05f + 0.95f * x * x);
            }
        }
        finish(s, 0.45f, sr, 0.01, 0.004);
        break;
    }
    case Kind::Fall: {
        dsp::Svf band[2];
        for (size_t i = 0; i < n; ++i) {
            const float x = float(i) / float(n);
            if (i % EVERY == 0) for (auto& f : band) f.set(sr, 9000.f * std::pow(1.f / 45.f, x), 0.35f);
            const float level = (1 - x) * (1 - x);
            s.left[i] = band[0].process(noise[0].next()) * level;
            s.right[i] = band[1].process(noise[1].next()) * level;
        }
        finish(s, 0.45f, sr, 0.003, 0.02);
        break;
    }
    default: {      // a drum as large as a room, on the lowest note of the key
        float low = dsp::midiToHz(float(key % 12 + 24));
        if (low < 36) low *= 2;
        double phase = 0;
        dsp::Svf dark[2];
        for (size_t i = 0; i < n; ++i) {
            const float t = float(i) / sr, x = float(i) / float(n);
            phase += double(low * (1 + 2.2f * std::exp(-t * 22))) / sr;
            const float body = std::tanh(1.8f * dsp::fastSine(float(phase - std::floor(phase)))) * std::exp(-t * 2.2f);
            if (i % EVERY == 0) for (auto& f : dark) f.set(sr, 200.f + 7000.f * std::exp(-t * 3.5f), 0.f);
            const float air = 0.5f * std::exp(-t * 1.8f), end = 1 - x * x;
            s.left[i] = (body + dark[0].process(noise[0].next()) * air) * end;
            s.right[i] = (body + dark[1].process(noise[1].next()) * air) * end;
        }
        finish(s, 0.8f, sr, 0, 0.02);
        break;
    }
    }
    return s;
}

Stereo reversedEcho(const Stereo& sound, double seconds, float sr) {
    const size_t n = size_t(std::max(1.0, seconds * sr)), heard = sound.left.size();
    // The echo of a hall: noise that dies away by 50 dB over the length that is wanted
    int size = 2;
    while (size_t(size) < n + heard) size *= 2;
    const dsp::Fft fft(size);
    const auto echo = [&](const std::vector<float>& in, dsp::Rng noise) {
        std::vector<float> re(size_t(size), 0.f), im(size_t(size), 0.f), hr(size_t(size), 0.f), hi(size_t(size), 0.f);
        std::copy(in.begin(), in.end(), re.begin());
        for (size_t i = 0; i < n; ++i) hr[i] = noise.next() * std::exp(-5.8f * float(i) / float(n));
        fft.forward(re.data(), im.data());
        fft.forward(hr.data(), hi.data());
        for (int k = 0; k < size; ++k) {
            const size_t i = size_t(k);
            const float hz = float(std::min(k, size - k)) * sr / float(size);
            // Neither rumble nor hiss
            const float g = std::min(1.f, hz / 180.f) / (1 + hz / 7000.f);
            const float r = (re[i] * hr[i] - im[i] * hi[i]) * g, m = (re[i] * hi[i] + im[i] * hr[i]) * g;
            re[i] = r;
            im[i] = m;
        }
        fft.inverse(re.data(), im.data());
        re.resize(n);
        std::reverse(re.begin(), re.end());
        return re;
    };
    Stereo out { echo(sound.left, { 0x2545f491u }), echo(sound.right, { 0x6c078965u }) };
    finish(out, 0.5f, sr, 0.01, 0.004);
    return out;
}

} // namespace halfstar::sweeps
