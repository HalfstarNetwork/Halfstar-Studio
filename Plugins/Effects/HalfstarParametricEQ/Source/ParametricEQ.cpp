// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Parametric EQ — VST3 plugin built with the Halfstar Plugin Kit.
#include "halfstar/kit/EqBand.h"
#include "halfstar/kit/Vst3Plugin.h"

#include <array>

namespace halfstar::plugins {

using dsp::EqBand;

constexpr int BANDS = 8;
// Settings of a band, one after the other; the volume comes after the last band
namespace BandP { enum { Type, Freq, Gain, Q, On, Count }; }
constexpr int OUTPUT = BANDS * BandP::Count;

static const std::vector<std::string>& shapes() {
    static const std::vector<std::string> names = { "Off", "Bell", "Low shelf", "High shelf", "Low cut 12", "Low cut 24", "Low cut 48",
                                                    "High cut 12", "High cut 24", "High cut 48", "Notch" };
    return names;
}

static const kit::ParamTable& table() {
    using namespace kit;
    static const ParamTable t = [] {
        // The usual start: a shelf at each end and two bells, flat until they are moved
        static const int type[BANDS] = { 2, 1, 1, 3, 0, 0, 0, 0 };
        static const float freq[BANDS] = { 100, 400, 2500, 8000, 60, 200, 1000, 5000 };
        ParamTable out;
        for (int b = 0; b < BANDS; ++b) {
            const std::string n = " " + std::to_string(b + 1), group = "Band" + n;
            out.push_back(C("Type" + n, shapes(), type[b], group));
            out.push_back(P("Freq" + n, 20, 20000, freq[b], Kind::Log, "Hz", group));
            out.push_back(P("Gain" + n, -24, 24, 0, Kind::Linear, "dB", group));
            out.push_back(P("Q" + n, 0.1f, 18, 0.7071f, Kind::Log, "", group));
            out.push_back(C("Works on" + n, { "Stereo", "Middle", "Sides" }, 0, group));
        }
        out.push_back(P("Output", -24, 24, 0, Kind::Linear, "dB", "Output"));
        return out;
    }();
    return t;
}

class ParametricEq : public kit::Processor {
    struct Band {
        EqBand eq;
        int type = -1;
        float freq = 0, gain = 0, q = 0;    // where the filter is now: it slides to its settings, without clicks
    };
    std::array<Band, BANDS> bands;
    float sr = 48000, out = -1.f;
    static constexpr int STEP = 32;         // samples between two updates of a filter that moves

    void update(Band& b, const float* p) {
        using namespace BandP;
        const int type = std::clamp(int(p[Type]), 0, int(shapes().size()) - 1);
        const float freq = std::log2(p[Freq]), q = std::log2(p[Q]);
        const bool fresh = type != b.type;
        if (!fresh && b.freq == freq && b.gain == p[Gain] && b.q == q) return;
        auto slide = [&](float& now, float to, float close) { now = fresh || std::abs(to - now) < close ? to : now + (to - now) * 0.12f; };
        slide(b.freq, freq, 0.002f);
        slide(b.gain, p[Gain], 0.02f);
        slide(b.q, q, 0.005f);
        int slope = 12;
        const auto shape = EqBand::shapeOf(shapes()[size_t(type)], &slope);
        const int before = b.eq.count;
        b.eq.set(shape, sr, std::exp2(b.freq), b.gain, std::exp2(b.q), slope);
        if (fresh || before != b.eq.count) b.eq.reset();
        b.type = type;
    }

public:
    void prepare(float s) override { sr = s; reset(); }
    void reset() override {
        for (auto& b : bands) { b.eq.reset(); b.type = -1; }
        out = -1.f;
    }
    void process(float* L, float* R, int n, const float* p, const kit::ProcessContext&, const kit::NoteEvent*, int) override {
        const float target = dsp::dbToGain(p[OUTPUT]);
        if (out < 0) out = target;
        for (int at = 0; at < n; at += STEP) {
            const int m = std::min(STEP, n - at);
            float* l = L + at;
            float* r = R + at;
            for (int k = 0; k < BANDS; ++k) {
                Band& b = bands[size_t(k)];
                const float* s = p + k * BandP::Count;
                update(b, s);
                if (!b.eq.count) continue;
                const int where = int(s[BandP::On]);
                if (where == 0) {
                    for (int i = 0; i < m; ++i) { l[i] = b.eq.process(l[i], 0); r[i] = b.eq.process(r[i], 1); }
                    continue;
                }
                for (int i = 0; i < m; ++i) {
                    float mid = (l[i] + r[i]) * 0.5f, side = (l[i] - r[i]) * 0.5f;
                    if (where == 1) mid = b.eq.process(mid, 0);
                    else side = b.eq.process(side, 0);
                    l[i] = mid + side;
                    r[i] = mid - side;
                }
            }
            for (int i = 0; i < m; ++i) {
                out += (target - out) * 0.004f;
                l[i] *= out;
                r[i] *= out;
            }
        }
    }
};

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar Parametric EQ", "Fx|EQ", { 0xD54B4830, 0x8801423C, 0xB06906C8, 0x72E14E7E }, false, false, "",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::plugins::table(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::plugins::ParametricEq()); } } })
