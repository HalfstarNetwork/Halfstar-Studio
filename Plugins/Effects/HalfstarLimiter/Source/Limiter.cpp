// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Limiter — VST3 plugin built with the Halfstar Plugin Kit.
#include "LimiterParams.h"
#include "halfstar/kit/Dsp.h"
#include "halfstar/kit/Vst3Plugin.h"

#include <array>
#include <cmath>
#include <numbers>

namespace halfstar::plugins {

using namespace halfstar::dsp;

// ---------------------------------------------------------------------------
// Look-ahead limiter (5 ms) for the master bus. It also listens between the samples: a converter, or
// an MP3, goes through peaks there that no sample shows, and they clip all the same.
// The gain comes down in a straight line that arrives exactly on the peak: nothing is left to cut.
// ---------------------------------------------------------------------------
class LimiterEffect : public kit::Processor {
    float sr = 48000, env = 1.f, gr = 0;
    DelayLine d[2];
    int look = 240;
    // The loudest of the last samples. Only those that nothing louder follows are kept, from the
    // loudest to the last one: the answer is always the first, whatever the length of the look-ahead
    struct Loudest {
        struct Peak { float level; unsigned at; };
        std::vector<Peak> kept;     // a ring, as long as the look-ahead
        unsigned first = 0, count = 0, now = 0;
        void resize(int n) { kept.assign(size_t(std::max(1, n)), {}); clear(); }
        void clear() { first = count = now = 0; }
        float push(float level) {
            const unsigned size = unsigned(kept.size());
            if (count && now - kept[first].at >= size) { first = (first + 1) % size; --count; }
            while (count && kept[(first + count - 1) % size].level <= level) --count;
            kept[(first + count++) % size] = { level, now++ };
            return kept[first].level;
        }
    } loudest;
    // The highest between two samples: the sound at three places in between
    static constexpr int TAPS = 32, BETWEEN = 3;
    std::array<std::array<float, TAPS>, BETWEEN> fir {};
    std::array<std::array<float, TAPS * 2>, 2> past {};     // twice, to be read in one piece
    int at = 0;
    float highest(float l, float r) {
        at = (at + TAPS - 1) % TAPS;
        past[0][size_t(at)] = past[0][size_t(at + TAPS)] = l;
        past[1][size_t(at)] = past[1][size_t(at + TAPS)] = r;
        float most = std::max(std::abs(past[0][size_t(at + TAPS / 2)]), std::abs(past[1][size_t(at + TAPS / 2)]));
        for (const auto& c : fir) {
            float a = 0, b = 0;
            for (size_t k = 0; k < TAPS; ++k) { a += c[k] * past[0][size_t(at) + k]; b += c[k] * past[1][size_t(at) + k]; }
            most = std::max(most, std::max(std::abs(a), std::abs(b)));
        }
        return most;
    }
    // The gains that lead to the peak, and their mean
    std::vector<float> ramp;
    size_t rampAt = 0;
    double sum = 0;
public:
    LimiterEffect() {
        for (int b = 0; b < BETWEEN; ++b)
            for (int k = 0; k < TAPS; ++k) {
                const double x = k - TAPS / 2 + double(b + 1) / (BETWEEN + 1), w = 0.5 + 0.5 * std::cos(std::numbers::pi * x / (TAPS / 2.0 + 0.5));
                fir[size_t(b)][size_t(k)] = float(std::sin(std::numbers::pi * x) / (std::numbers::pi * x) * w);
            }
    }
    void prepare(float s) override {
        sr = s; look = int(sr * 0.005f);
        d[0].resize(look + 4); d[1].resize(look + 4);
        loudest.resize(look);
        ramp.assign(size_t(std::max(1, look - TAPS / 2 - 1)), 1.f);
        reset();
    }
    void reset() override { d[0].clear(); d[1].clear(); loudest.clear(); env = 1; for (auto& x : past) x.fill(0); at = 0; std::fill(ramp.begin(), ramp.end(), 1.f); rampAt = 0; sum = double(ramp.size()); }
    float meter() const override { return gr; }
    int latency() const override { return look - 1; }   // the delay line reads its last sample at 1
    void process(float* L, float* R, int n, const float* p, const kit::ProcessContext&, const kit::NoteEvent*, int) override {
        using namespace LimP;
        float in = dbToGain(p[Gain]), ceil = dbToGain(p[Ceiling]);
        float rel = std::exp(-1.f / (sr * p[Release] * 0.001f));
        float minG = 1;
        for (int i = 0; i < n; ++i) {
            float l = L[i] * in, r = R[i] * in;
            const float peak = loudest.push(highest(l, r)) * 1.003f;
            float target = peak > ceil ? ceil / peak : 1.f;
            env = target < env ? target : target + (env - target) * rel;
            if (env > 0.99999f) env = 1;
            sum += double(env) - double(ramp[rampAt]);
            ramp[rampAt] = env;
            if (++rampAt >= ramp.size()) rampAt = 0;
            d[0].push(l); d[1].push(r);
            const float g = std::min(1.f, float(sum / double(ramp.size())));
            L[i] = std::clamp(d[0].read(float(look)) * g, -ceil, ceil);
            R[i] = std::clamp(d[1].read(float(look)) * g, -ceil, ceil);
            minG = std::min(minG, g);
        }
        gr = -gainToDb(minG);
    }
};

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar Limiter", "Fx|Dynamics|Mastering", { 0xF0B98761, 0x42A0425D, 0x9209E1D6, 0x939464BC }, false, false, "Gain reduction",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::params::limiter(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::plugins::LimiterEffect()); } } })
