// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Dynamic EQ — VST3 plugin built with the Halfstar Plugin Kit.
//
// Each band listens to its own frequencies, in the sound or in another track. Under its threshold
// it does nothing; above, it moves towards its gain, and comes back when it is quiet again.
#include "halfstar/kit/EqBand.h"
#include "halfstar/kit/Vst3Plugin.h"

#include <array>

namespace halfstar::plugins {

using namespace halfstar::dsp;

constexpr int BANDS = 4;
namespace BandP { enum { Type, Freq, Gain, Q, Threshold, Key, Count }; }
namespace DynP { enum { Track = BANDS * BandP::Count, Attack, Release, Output, Count }; }

static const kit::ParamTable& table() {
    using namespace kit;
    static const ParamTable t = [] {
        // The mud and the harshness of a voice; two more when they are needed
        static const int type[BANDS] = { 1, 1, 0, 0 };
        static const float freq[BANDS] = { 250, 3200, 90, 8000 }, gain[BANDS] = { -5, -5, -6, -6 }, threshold[BANDS] = { -28, -34, -26, -40 };
        ParamTable out;
        for (int b = 0; b < BANDS; ++b) {
            const std::string n = " " + std::to_string(b + 1), group = "Band" + n;
            out.push_back(C("Type" + n, { "Off", "Bell", "Low shelf", "High shelf" }, type[b], group));
            out.push_back(P("Freq" + n, 20, 20000, freq[b], Kind::Log, "Hz", group));
            out.push_back(P("Gain" + n, -24, 24, gain[b], Kind::Linear, "dB", group));
            out.push_back(P("Q" + n, 0.3f, 12, 1.2f, Kind::Log, "", group));
            out.push_back(P("Threshold" + n, -72, 0, threshold[b], Kind::Linear, "dB", group));
            out.push_back(C("Hears" + n, { "This sound", "The other track" }, 0, group));
        }
        out.push_back(P("Other track", 0, 128, 0, Kind::Int, "track", "Movement"));
        out.push_back(P("Attack", 0.5f, 100, 8, Kind::Log, "ms", "Movement"));
        out.push_back(P("Release", 20, 1000, 120, Kind::Log, "ms", "Movement"));
        out.push_back(P("Output", -24, 24, 0, Kind::Linear, "dB", "Movement"));
        return out;
    }();
    return t;
}

class DynamicEq : public kit::Processor {
    static constexpr int STEP = 16;         // samples between two positions of the filters
    struct Band {
        EqBand eq;
        Biquad ear;                         // what it listens to
        int type = -1;
        float freq = 0, q = 0, level = 0, gain = 0, set = 1e9f;     // gain: now, in dB
    };
    std::array<Band, BANDS> bands;
    float sr = 48000, out = -1, gr = 0;

public:
    void prepare(float s) override { sr = s; reset(); }
    void reset() override { bands = {}; out = -1; gr = 0; }
    float meter() const override { return gr; }
    void process(float* L, float* R, int n, const float* p, const kit::ProcessContext& ctx, const kit::NoteEvent*, int) override {
        const float fall = std::exp(-1 / (0.012f * sr));        // the level holds between two waves
        const float attack = std::exp(-float(STEP) / (p[DynP::Attack] * 0.001f * sr)), release = std::exp(-float(STEP) / (p[DynP::Release] * 0.001f * sr));
        const bool other = p[DynP::Track] >= 0.5f && ctx.sideL;
        const float target = dbToGain(p[DynP::Output]);
        if (out < 0) out = target;
        float most = 0;
        for (int b = 0; b < BANDS; ++b) {
            Band& k = bands[size_t(b)];
            const float* s = p + b * BandP::Count;
            const int type = std::clamp(int(s[BandP::Type] + 0.5f), 0, 3);
            if (type != k.type) { k.eq.reset(); k.ear.reset(); k.type = type; k.gain = k.level = 0; k.set = 1e9f; k.freq = 0; }
        }
        for (int at = 0; at < n; at += STEP) {
            const int m = std::min(STEP, n - at);
            float* l = L + at;
            float* r = R + at;
            // All of them hear the sound as it came in, not what the others did to it
            float inL[STEP], inR[STEP];
            std::copy_n(l, m, inL);
            std::copy_n(r, m, inR);
            for (int b = 0; b < BANDS; ++b) {
                Band& k = bands[size_t(b)];
                if (!k.type) continue;
                const float* s = p + b * BandP::Count;
                if (k.freq != s[BandP::Freq] || k.q != s[BandP::Q]) {
                    const bool fresh = k.freq <= 0;
                    k.freq = fresh ? s[BandP::Freq] : k.freq * std::pow(s[BandP::Freq] / k.freq, 0.15f);
                    k.q = fresh ? s[BandP::Q] : k.q * std::pow(s[BandP::Q] / k.q, 0.15f);
                    if (std::abs(k.freq / s[BandP::Freq] - 1) < 0.001f) k.freq = s[BandP::Freq];
                    if (std::abs(k.q / s[BandP::Q] - 1) < 0.001f) k.q = s[BandP::Q];
                    k.ear.set(k.type == 1 ? Biquad::BandPass : k.type == 2 ? Biquad::LowPass : Biquad::HighPass, sr, k.freq, k.type == 1 ? k.q : 0.7071f);
                    k.set = 1e9f;
                }
                const bool side = s[BandP::Key] >= 0.5f;
                for (int i = 0; i < m; ++i) {
                    const float x = !side ? inL[i] : other ? ctx.sideL[at + i] : 0.f, y = !side ? inR[i] : other ? ctx.sideR[at + i] : 0.f;
                    k.level = std::max(std::max(std::abs(k.ear.process(x, 0)), std::abs(k.ear.process(y, 1))), k.level * fall);
                }
                const float over = std::max(0.f, gainToDb(std::max(k.level, 1e-6f)) - s[BandP::Threshold]);
                const float reach = s[BandP::Gain], to = std::copysign(std::min(std::abs(reach), over * 0.8f), reach);
                k.gain = to + (k.gain - to) * (std::abs(to) > std::abs(k.gain) ? attack : release);
                if (std::abs(k.gain) < 0.06f) k.gain = to;
                if (std::abs(k.gain - k.set) > 0.02f || (k.gain == 0 && k.set != 0)) {
                    // Always there, also at 0 dB: a filter that comes and goes would click
                    const float g = std::abs(k.gain) < 0.0501f ? std::copysign(0.0501f, reach) : k.gain;
                    k.eq.set(k.type == 1 ? EqBand::Bell : k.type == 2 ? EqBand::LowShelf : EqBand::HighShelf, sr, k.freq, g, k.type == 1 ? k.q : 0.7071f);
                    k.set = k.gain;
                }
                for (int i = 0; i < m; ++i) { l[i] = k.eq.process(l[i], 0); r[i] = k.eq.process(r[i], 1); }
                most = std::max(most, std::abs(k.gain));
            }
            for (int i = 0; i < m; ++i) {
                out += (target - out) * 0.004f;
                l[i] *= out;
                r[i] *= out;
            }
        }
        gr = most;
    }
};

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar Dynamic EQ", "Fx|EQ", { 0x9B36D05F, 0x18C74EA2, 0x8D5AF216, 0xE3714B0C }, false, true, "Movement",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::plugins::table(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::plugins::DynamicEq()); } } })
