// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Gate — VST3 plugin built with the Halfstar Plugin Kit.
#include "halfstar/kit/Dsp.h"
#include "halfstar/kit/Vst3Plugin.h"

namespace halfstar::plugins {

namespace GateP { enum { Pattern, Rate, Length, Smooth, Amount, Count }; }

// 16 steps each, bit 15 = first step
struct GatePattern { const char* name; unsigned short steps; };
static const GatePattern kPatterns[] = {
    { "Trance", 0xBBBB }, { "Off-beat", 0x2222 }, { "Eighths", 0xAAAA }, { "Gallop", 0xDDDD }, { "Garage chop", 0xA4B2 },
    { "Dembow", 0x9292 }, { "Afro 3-2", 0x9228 }, { "Triplet feel", 0x9249 }, { "Half-time", 0xF0F0 }, { "Syncopated", 0xB5AD },
};

static const kit::ParamTable& table() {
    using namespace kit;
    static const ParamTable t = [] {
        std::vector<std::string> names;
        for (const auto& g : kPatterns) names.push_back(g.name);
        return ParamTable {
            C("Pattern", names, 0, "Gate"),
            C("Rate", { "1/8", "1/16", "1/32" }, 1, "Gate"),
            P("Length", 0.1f, 1, 0.7f, Kind::Linear, "%", "Gate"),
            P("Smooth", 0.001f, 0.06f, 0.006f, Kind::Log, "s", "Gate"),
            P("Amount", 0, 1, 1, Kind::Linear, "%", "Gate"),
        };
    }();
    return t;
}

class GateEffect : public kit::Processor {
    dsp::Smoothed gain;
public:
    void prepare(float) override { gain.reset(1.f); }
    void reset() override { gain.reset(1.f); }
    void process(float* L, float* R, int n, const float* p, const kit::ProcessContext& ctx, const kit::NoteEvent*, int) override {
        using namespace GateP;
        static const double beats[] = { 0.5, 0.25, 0.125 };
        const double length = beats[std::clamp(int(p[Rate]), 0, 2)];
        const double step = ctx.bpm / 60.0 / ctx.sampleRate / length;
        double pos = ctx.ppqPosition / length;
        const unsigned steps = kPatterns[std::clamp(int(p[Pattern]), 0, int(std::size(kPatterns)) - 1)].steps;
        gain.setTime(ctx.sampleRate, p[Smooth]);
        for (int i = 0; i < n; ++i, pos += step) {
            float open = 1.f;
            if (ctx.playing) {
                const double cell = std::floor(pos);
                const int s = int((long long)(cell) & 15);
                open = (steps >> (15 - s) & 1u) && pos - cell < p[Length] ? 1.f : 0.f;
            }
            gain.target = 1.f - p[Amount] * (1.f - open);
            const float g = gain.next();
            L[i] *= g;
            R[i] *= g;
        }
    }
};

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar Gate", "Fx|Dynamics", { 0xF0B8BD32, 0xCDA5AA99, 0x9F08BB62, 0x0FF573AC }, false, false, "",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::plugins::table(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::plugins::GateEffect()); } } })
