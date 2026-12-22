// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Denoise — VST3 plugin built with the Halfstar Plugin Kit.
//
// A steady noise is always there, a voice is not: at each frequency, the lowest level of the last
// seconds is that of the noise (minimum statistics, R. Martin, 2001). What does not rise above it is
// turned down, following the level little by little so that the noise that is left does not twinkle
// (decision-directed gain, Ephraim and Malah, 1984).
#include "halfstar/kit/Dsp.h"
#include "halfstar/kit/Spectral.h"
#include "halfstar/kit/Vst3Plugin.h"

namespace halfstar::plugins {

using namespace halfstar::dsp;

namespace DenoiseP { enum { Reduction, Sensitivity, Hum, Listen, Count }; }

static const kit::ParamTable& table() {
    using namespace kit;
    static const ParamTable t = {
        P("Reduction", 0, 40, 15, Kind::Linear, "dB", "Noise"),
        P("Sensitivity", -12, 12, 0, Kind::Linear, "dB", "Noise"),
        C("Hum", { "Off", "50 Hz", "60 Hz" }, 0, "Noise"),
        B("Listen", false, "Noise"),
    };
    return t;
}

class Denoise : public kit::Processor {
    static constexpr int PARTS = 8, NOTCHES = 8;
    static constexpr float MEMORY = 2.4f;       // seconds that are looked at
    static constexpr float BIAS = 1.85f;        // the average of a noise, from the lowest it goes (measured)
    Spectral spectral;
    float sr = 48000, gr = 0;
    int heard = 0, begun = 0, quiet = 0, part = 0, inPart = 0, partFrames = 1;
    std::vector<float> smooth, noise, before;       // the level, that of the noise, what was kept of the last frame
    std::array<std::vector<float>, PARTS> least;    // the lowest of each part of the memory
    std::array<Biquad, NOTCHES> notches;
    int hum = 0;

    float frames(float seconds) const { return seconds * sr / float(spectral.hop()); }

    void learn(const float* power, int bins) {
        double now = 0, known = 0;
        for (int k = 1; k < bins; ++k) { now += double(power[k]); known += double(noise[size_t(k)]); }
        if (now < 1e-11) return;                    // nothing plays: between two clips
        if (heard && now < known * 0.1) { if (++quiet < int(frames(1.f))) return; }       // the end of a clip, or a noise that has really stopped
        else quiet = 0;
        // The first frames are not full yet; the next ones are averaged, one alone says little
        constexpr int SKIPPED = 4, FIRST = 10;
        if (++begun <= SKIPPED) return;
        const bool starting = begun <= SKIPPED + FIRST;
        const float keep = starting ? 1 - 1.f / float(begun - SKIPPED) : std::exp(-1.f / frames(0.075f));
        for (int k = 0; k < bins; ++k) {
            // With its neighbours: steadier
            const float p = 0.25f * power[std::max(0, k - 1)] + 0.5f * power[k] + 0.25f * power[std::min(bins - 1, k + 1)];
            float& s = smooth[size_t(k)];
            s = s * keep + p * (1 - keep);
        }
        if (starting) return;
        if (!heard) for (auto& l : least) std::copy(smooth.begin(), smooth.end(), l.begin());
        if (++inPart >= partFrames) {
            inPart = 0;
            part = (part + 1) % PARTS;
            std::copy(smooth.begin(), smooth.end(), least[size_t(part)].begin());
        }
        // Slowly up, so that a note that is held is not taken for a noise
        const float rise = heard < int(frames(MEMORY)) ? 1e9f : std::pow(10.f, 0.5f / frames(1.f));
        for (int k = 0; k < bins; ++k) {
            const size_t i = size_t(k);
            least[size_t(part)][i] = std::min(least[size_t(part)][i], smooth[i]);
            float low = least[0][i];
            for (const auto& l : least) low = std::min(low, l[i]);
            noise[i] = std::min(low * BIAS, std::max(noise[i], 1e-14f) * rise);
        }
        ++heard;
    }

public:
    void prepare(float s) override {
        sr = s;
        spectral.prepare(sr > 120000 ? 8192 : sr > 60000 ? 4096 : 2048);
        for (auto* v : { &smooth, &noise, &before }) v->assign(size_t(spectral.bins()), 0.f);
        for (auto& l : least) l.assign(size_t(spectral.bins()), 0.f);
        partFrames = std::max(1, int(frames(MEMORY / PARTS)));
        reset();
    }
    void reset() override {
        spectral.reset();
        for (auto* v : { &smooth, &noise, &before }) std::fill(v->begin(), v->end(), 0.f);
        for (auto& n : notches) n.reset();
        heard = begun = quiet = part = inPart = 0;
        gr = 0;
    }
    int latency() const override { return spectral.latency(); }
    float meter() const override { return gr; }
    void process(float* L, float* R, int n, const float* p, const kit::ProcessContext&, const kit::NoteEvent*, int) override {
        using namespace DenoiseP;
        const bool listen = p[Listen] >= 0.5f;
        // The hum of the mains and its harmonics: narrower than what the frames can tell apart
        const int mains = int(p[Hum] + 0.5f);
        if (mains) {
            if (mains != hum) for (int k = 0; k < NOTCHES; ++k) { notches[size_t(k)].reset(); notches[size_t(k)].set(Biquad::Notch, sr, float(k + 1) * (mains == 1 ? 50.f : 60.f), 12.f + 6.f * float(k)); }
            for (auto& notch : notches) for (int i = 0; i < n; ++i) { L[i] = notch.process(L[i], 0); R[i] = notch.process(R[i], 1); }
        }
        hum = mains;
        const float floor = dbToGain(-p[Reduction]), over = dbToGain(2 * p[Sensitivity]);
        spectral.process(L, R, n, [&](const float* power, float* gain, int bins) {
            learn(power, bins);
            // The first moments: not sure yet of what is noise
            const float sure = std::min(1.f, float(heard) / std::max(1.f, frames(0.25f)));
            const float follow = std::exp(-1.f / frames(0.5f));
            double in = 0, out = 0;
            for (int k = 0; k < bins; ++k) {
                const size_t i = size_t(k);
                const float level = std::max(noise[i] * over, 1e-14f), now = power[k] / level;
                const float voice = follow * before[i] / level + (1 - follow) * std::max(0.f, now - 1);
                const float g = voice / (1 + voice);
                before[i] = g * g * power[k];
                gain[k] = 1 + (floor + (1 - floor) * g - 1) * sure;
            }
            // Side by side they do not differ much
            float left = gain[0];
            for (int k = 1; k + 1 < bins; ++k) { const float own = gain[k]; gain[k] = 0.25f * left + 0.5f * own + 0.25f * gain[k + 1]; left = own; }
            for (int k = 1; k < bins; ++k) { in += double(power[k]); out += double(power[k]) * gain[k] * gain[k]; }
            if (listen) for (int k = 0; k < bins; ++k) gain[k] = 1 - gain[k];       // what is taken away
            const float now = in > 1e-11 ? float(-10 * std::log10(std::max(out / in, 1e-6))) : 0.f;
            gr += (now - gr) * 0.3f;
        });
    }
};

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar Denoise", "Fx|Restoration", { 0x5B0E1C77, 0xE6A94D02, 0x93D1F85A, 0x2C7746BE }, false, false, "Noise reduction",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::plugins::table(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::plugins::Denoise()); } } })
