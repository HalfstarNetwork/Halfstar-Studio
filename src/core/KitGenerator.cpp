#include "KitGenerator.h"
#include "audio/Sample.h"
#include "dsp/Dsp.h"

#include <QDir>
#include <QFileInfo>
#include <functional>
#include <vector>

namespace halfstar::KitGenerator {

using namespace dsp;

namespace {
constexpr int SR = 48000;

struct Buf {
    std::vector<float> l, r;
    explicit Buf(double seconds) : l(size_t(seconds * SR), 0.f), r(size_t(seconds * SR), 0.f) {}
    int n() const { return int(l.size()); }
    void normalize(float peak = 0.9f) {
        float m = 1e-6f;
        for (int i = 0; i < n(); ++i) m = std::max(m, std::max(std::abs(l[size_t(i)]), std::abs(r[size_t(i)])));
        for (int i = 0; i < n(); ++i) { l[size_t(i)] *= peak / m; r[size_t(i)] *= peak / m; }
    }
    void fadeOut(double seconds = 0.005) {
        int f = int(seconds * SR);
        for (int i = 0; i < f && i < n(); ++i) {
            float g = float(i) / f;
            l[size_t(n() - 1 - i)] *= g; r[size_t(n() - 1 - i)] *= g;
        }
    }
    bool save(const QString& path) { fadeOut(); return SampleCache::writeWav(path, l.data(), r.data(), n(), SR, 24); }
};

Buf kick() {
    Buf b(0.7);
    double ph = 0;
    Rng rng;
    for (int i = 0; i < b.n(); ++i) {
        float t = float(i) / SR;
        float f = 45.f + 190.f * std::exp(-t * 28.f);
        ph += f / SR;
        float body = std::sin(float(ph) * TWO_PI) * std::exp(-t * 5.5f);
        float click = rng.next() * std::exp(-t * 600.f) * 0.5f;
        float s = std::tanh((body + click) * 1.8f);
        b.l[size_t(i)] = b.r[size_t(i)] = s;
    }
    b.normalize();
    return b;
}

Buf snare() {
    Buf b(0.45);
    Rng rng;
    Biquad bp; bp.set(Biquad::BandPass, SR, 4500, 0.7f);
    double ph = 0;
    for (int i = 0; i < b.n(); ++i) {
        float t = float(i) / SR;
        ph += (185.f + 60.f * std::exp(-t * 40.f)) / SR;
        float tone = std::sin(float(ph) * TWO_PI) * std::exp(-t * 22.f);
        float noise = bp.process(rng.next()) * std::exp(-t * 14.f) * 2.5f;
        b.l[size_t(i)] = b.r[size_t(i)] = std::tanh(tone * 0.8f + noise);
    }
    b.normalize(0.85f);
    return b;
}

Buf clap() {
    Buf b(0.5);
    Rng rng;
    Biquad bp; bp.set(Biquad::BandPass, SR, 1300, 1.2f);
    Biquad hp; hp.set(Biquad::HighPass, SR, 600, 0.7f);
    const float bursts[] = { 0.f, 0.011f, 0.023f, 0.034f };
    for (int i = 0; i < b.n(); ++i) {
        float t = float(i) / SR;
        float env = 0;
        for (float s : bursts) if (t >= s) env = std::max(env, std::exp(-(t - s) * (s == bursts[3] ? 18.f : 160.f)));
        float x = hp.process(bp.process(rng.next())) * env * 3.f;
        // léger élargissement stéréo
        b.l[size_t(i)] = x;
        b.r[size_t(i)] = x * 0.9f + (i > 30 ? b.l[size_t(i - 30)] * 0.1f : 0.f);
    }
    b.normalize(0.85f);
    return b;
}

Buf hat(double len, float decay) {
    Buf b(len);
    // Bruit métallique : somme d'oscillateurs carrés à rapports inharmoniques
    const float ratios[] = { 2.f, 3.f, 4.16f, 5.43f, 6.79f, 8.21f };
    double ph[6] = {};
    Biquad hp; hp.set(Biquad::HighPass, SR, 7000, 0.7f);
    Biquad hp2; hp2.set(Biquad::HighPass, SR, 7000, 0.7f);
    Rng rng;
    for (int i = 0; i < b.n(); ++i) {
        float t = float(i) / SR;
        float x = 0;
        for (int k = 0; k < 6; ++k) { ph[k] += 40.f * ratios[k] * 8.f / SR; x += (std::fmod(ph[k], 1.0) < 0.5 ? 1.f : -1.f); }
        x = x * 0.15f + rng.next() * 0.5f;
        float env = std::exp(-t * decay);
        x = hp2.process(hp.process(x)) * env;
        b.l[size_t(i)] = b.r[size_t(i)] = x;
    }
    b.normalize(0.8f);
    return b;
}

Buf rim() {
    Buf b(0.15);
    double ph1 = 0, ph2 = 0;
    for (int i = 0; i < b.n(); ++i) {
        float t = float(i) / SR;
        ph1 += 1700.0 / SR; ph2 += 520.0 / SR;
        float x = (std::sin(float(ph1) * TWO_PI) * 0.6f + std::sin(float(ph2) * TWO_PI)) * std::exp(-t * 70.f);
        b.l[size_t(i)] = b.r[size_t(i)] = std::tanh(x * 2.f);
    }
    b.normalize(0.8f);
    return b;
}

Buf perc() {
    Buf b(0.3);
    double ph = 0;
    for (int i = 0; i < b.n(); ++i) {
        float t = float(i) / SR;
        ph += (420.f + 300.f * std::exp(-t * 60.f)) / SR;
        float x = std::sin(float(ph) * TWO_PI) * std::exp(-t * 18.f);
        b.l[size_t(i)] = b.r[size_t(i)] = x;
    }
    b.normalize(0.8f);
    return b;
}

Buf crash() {
    Buf b(2.2);
    Rng rng;
    Biquad hp; hp.set(Biquad::HighPass, SR, 4500, 0.6f);
    Biquad pk; pk.set(Biquad::Peak, SR, 9000, 1.f, 6.f);
    for (int i = 0; i < b.n(); ++i) {
        float t = float(i) / SR;
        float env = std::exp(-t * 2.2f) * (1.f - std::exp(-t * 900.f));
        b.l[size_t(i)] = pk.process(hp.process(rng.next()), 0) * env;
        b.r[size_t(i)] = pk.process(hp.process(rng.next(), 1), 1) * env;
    }
    b.normalize(0.7f);
    return b;
}

Buf b808Sample() {
    Buf b(2.0);
    double ph = 0;
    for (int i = 0; i < b.n(); ++i) {
        float t = float(i) / SR;
        float f = midiToHz(36) * std::pow(2.f, 8.f / 12.f * std::exp(-t * 30.f));
        ph += f / SR;
        float x = std::tanh(std::sin(float(ph) * TWO_PI) * 2.f) * std::exp(-t * 1.6f);
        b.l[size_t(i)] = b.r[size_t(i)] = x;
    }
    b.normalize(0.9f);
    return b;
}

Buf snap() {
    Buf b(0.25);
    Rng rng;
    Biquad bp; bp.set(Biquad::BandPass, SR, 2800, 2.f);
    for (int i = 0; i < b.n(); ++i) {
        float t = float(i) / SR;
        float x = bp.process(rng.next()) * std::exp(-t * 45.f) * 3.f;
        b.l[size_t(i)] = b.r[size_t(i)] = x;
    }
    b.normalize(0.8f);
    return b;
}
} // namespace

void ensureKit(const QString& dir) {
    QDir().mkpath(dir);
    const std::vector<std::pair<QString, std::function<Buf()>>> sounds = {
        { "Kick.wav", kick },
        { "Snare.wav", snare },
        { "Clap.wav", clap },
        { "Hat fermé.wav", [] { return hat(0.12, 55.f); } },
        { "Hat ouvert.wav", [] { return hat(0.6, 7.f); } },
        { "Rim.wav", rim },
        { "Perc.wav", perc },
        { "Snap.wav", snap },
        { "Crash.wav", crash },
        { "808 (Do).wav", b808Sample },
    };
    for (auto& [name, gen] : sounds) {
        const QString path = QDir(dir).filePath(name);
        if (QFileInfo::exists(path)) continue;
        Buf b = gen();
        b.save(path);
    }
}

} // namespace halfstar::KitGenerator
