// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Smooth — VST3 plugin built with the Halfstar Plugin Kit.
//
// The spectrum is compared with a wider view of itself: where a frequency stands out of what is
// around it, it is turned down as much as it stands out, for as long as it does. Nothing depends on
// how loud the sound is, so there is no threshold to look for.
#include "halfstar/kit/Dsp.h"
#include "halfstar/kit/Spectral.h"
#include "halfstar/kit/Vst3Plugin.h"

namespace halfstar::plugins {

using namespace halfstar::dsp;

namespace SmoothP { enum { Amount, Detail, Speed, From, To, Listen, Count }; }

static const kit::ParamTable& table() {
    using namespace kit;
    static const ParamTable t = {
        P("Amount", 0, 1, 0.5f, Kind::Linear, "%", "Smooth"),
        P("Detail", 0, 1, 0.5f, Kind::Linear, "%", "Smooth"),
        P("Speed", 10, 500, 60, Kind::Log, "ms", "Smooth"),
        P("From", 60, 8000, 800, Kind::Log, "Hz", "Range"),
        P("To", 1000, 20000, 14000, Kind::Log, "Hz", "Range"),
        B("Listen", false, "Range"),
    };
    return t;
}

class Smooth : public kit::Processor {
    static constexpr int PER_OCTAVE = 12, BANDS = 9 * PER_OCTAVE;
    static constexpr float LOWEST = 40;
    Spectral spectral;
    float sr = 48000, gr = 0;
    std::array<float, BANDS> cut {};                // dB, now
    std::vector<float> place;                       // of each bin among the bands
    std::vector<int> begin, end;                    // bins of each band

public:
    void prepare(float s) override {
        sr = s;
        spectral.prepare(sr > 120000 ? 8192 : sr > 60000 ? 4096 : 2048);
        const float width = sr / float(spectral.latency());
        place.resize(size_t(spectral.bins()));
        for (size_t k = 0; k < place.size(); ++k) place[k] = std::log2(std::max(1.f, float(k) * width) / LOWEST) * PER_OCTAVE;
        begin.assign(BANDS, 0);
        end.assign(BANDS, 0);
        for (int b = 0; b < BANDS; ++b) {
            const float middle = LOWEST * std::exp2(float(b) / PER_OCTAVE), half = std::exp2(0.5f / PER_OCTAVE);
            // One bin on each side at least: low bands are narrower than a bin
            begin[size_t(b)] = std::clamp(int(middle / half / width), 1, spectral.bins() - 1);
            end[size_t(b)] = std::clamp(int(middle * half / width) + 1, begin[size_t(b)] + 1, spectral.bins());
        }
        reset();
    }
    void reset() override { spectral.reset(); cut.fill(0); gr = 0; }
    int latency() const override { return spectral.latency(); }
    float meter() const override { return gr; }
    void process(float* L, float* R, int n, const float* p, const kit::ProcessContext&, const kit::NoteEvent*, int) override {
        using namespace SmoothP;
        const bool listen = p[Listen] >= 0.5f;
        const float frame = float(spectral.hop()) / sr;
        const float attack = std::exp(-frame / 0.008f), release = std::exp(-frame / (p[Speed] * 0.001f));
        const float from = std::log2(p[From] / LOWEST) * PER_OCTAVE, to = std::log2(std::max(p[To], p[From]) / LOWEST) * PER_OCTAVE;
        const int around = int(std::lround(PER_OCTAVE * (1.6f - p[Detail])));      // what a frequency is compared with
        spectral.process(L, R, n, [&](const float* power, float* gain, int bins) {
            std::array<float, BANDS> level;
            float most = -200;
            for (int b = 0; b < BANDS; ++b) {
                float peak = 1e-14f;
                for (int k = begin[size_t(b)]; k < end[size_t(b)]; ++k) peak = std::max(peak, power[k]);
                most = std::max(most, level[size_t(b)] = 10 * std::log10(peak));
            }
            for (float& l : level) l = std::max(l, most - 70);      // silence does not make the rest stand out
            // The top of what is near, so that the gaps between two harmonics do not count
            std::array<float, BANDS> top, sum;
            for (int b = 0; b < BANDS; ++b) {
                top[size_t(b)] = level[size_t(b)];
                for (int k = std::max(0, b - 3); k <= std::min(BANDS - 1, b + 3); ++k) top[size_t(b)] = std::max(top[size_t(b)], level[size_t(k)] - 1.5f * float(std::abs(k - b)));
            }
            float deepest = 0;
            for (int b = 0; b < BANDS; ++b) {
                float total = 0, weight = 0;
                for (int k = std::max(0, b - around); k <= std::min(BANDS - 1, b + around); ++k) {
                    const float w = 1 - float(std::abs(k - b)) / float(around + 1);
                    total += w * top[size_t(k)];
                    weight += w;
                }
                sum[size_t(b)] = total / weight;
            }
            for (int b = 0; b < BANDS; ++b) {
                const float inside = std::clamp(std::min(float(b) - from, to - float(b)) / 3 + 1, 0.f, 1.f);     // the edges are soft
                const float target = most < -90 ? 0.f : std::min(24.f, std::max(0.f, top[size_t(b)] - sum[size_t(b)] - 2) * 1.6f * p[Amount]) * inside;
                float& c = cut[size_t(b)];
                c = target + (c - target) * (target > c ? attack : release);
                deepest = std::max(deepest, c);
            }
            for (int k = 1; k < bins; ++k) {
                const float at = std::clamp(place[size_t(k)], 0.f, float(BANDS - 1));
                const int b = std::min(int(at), BANDS - 2);
                gain[k] = dbToGain(-(cut[size_t(b)] + (cut[size_t(b) + 1] - cut[size_t(b)]) * (at - float(b))));
            }
            if (listen) for (int k = 0; k < bins; ++k) gain[k] = 1 - gain[k];       // what is taken away
            gr = deepest;
        });
    }
};

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar Smooth", "Fx|EQ", { 0x41D7E9A3, 0x0F6B4C28, 0xB85E3D91, 0x7AC21F64 }, false, false, "Gain reduction",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::plugins::table(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::plugins::Smooth()); } } })
