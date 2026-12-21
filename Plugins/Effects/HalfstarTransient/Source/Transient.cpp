// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Transient — VST3 plugin built with the Halfstar Plugin Kit.
//
// Two followers watch the sound, a quick one and a slow one. Where they differ is an attack or
// a tail; the difference, in decibels, does not depend on how loud the sound is.
#include "halfstar/kit/Dsp.h"
#include "halfstar/kit/Vst3Plugin.h"

namespace halfstar::plugins {

using namespace halfstar::dsp;

namespace TransientP { enum { Attack, Sustain, Speed, Output, Count }; }

static const kit::ParamTable& table() {
    using namespace kit;
    static const ParamTable t = {
        P("Attack", -1, 1, 0.4f, Kind::Linear, "%", "Transient"),
        P("Sustain", -1, 1, 0, Kind::Linear, "%", "Transient"),
        P("Speed", 5, 100, 25, Kind::Log, "ms", "Transient"),
        P("Output", -12, 12, 0, Kind::Linear, "dB", "Transient"),
    };
    return t;
}

class Transient : public kit::Processor {
    static constexpr float kRange = 15.f;       // dB at 100 %
    float sr = 48000, wave = 0, quick = -90, slow = -90, held = -90, tail = -90, gainDb = 0;
public:
    void prepare(float s) override { sr = s; reset(); }
    void reset() override { wave = 0; quick = slow = held = tail = -90; gainDb = 0; }
    void process(float* L, float* R, int n, const float* p, const kit::ProcessContext&, const kit::NoteEvent*, int) override {
        using namespace TransientP;
        const auto coef = [this](float ms) { return std::exp(-1.f / (sr * ms * 0.001f)); };
        const float quickUp = coef(0.3f), slowUp = coef(p[Speed]), down = coef(40), longDown = coef(400), smooth = coef(0.7f), hold = coef(20);
        const float out = dbToGain(p[Output]);
        const auto follow = [](float& e, float x, float up, float fall) { e = x + (e - x) * (x > e ? up : fall); };
        for (int i = 0; i < n; ++i) {
            wave = std::max({ std::abs(L[i]), std::abs(R[i]), wave * hold });      // from one wave to the next
            const float x = std::max(gainToDb(wave), -90.f);
            follow(quick, x, quickUp, down);
            follow(slow, x, slowUp, down);
            follow(held, x, quickUp, down);
            follow(tail, x, quickUp, longDown);
            // 14 dB between the followers is a full attack; the same for the tail. Under 2 dB they
            // only differ by the waves of a deep note
            const float attack = std::clamp((quick - slow - 2.f) / 12.f, 0.f, 1.f), sustain = std::clamp((tail - held - 2.f) / 12.f, 0.f, 1.f);
            // under -70 dB there is only noise to bring up
            const float target = quick > -70.f ? kRange * (p[Attack] * attack + p[Sustain] * sustain) : 0.f;
            gainDb = target + (gainDb - target) * smooth;
            const float g = std::exp(gainDb * 0.11512925f) * out;
            L[i] *= g;
            R[i] *= g;
        }
    }
};

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar Transient", "Fx|Dynamics", { 0x52C5FED9, 0xC8264D51, 0xB61D842D, 0xBF46D567 }, false, false, "",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::plugins::table(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::plugins::Transient()); } } })
