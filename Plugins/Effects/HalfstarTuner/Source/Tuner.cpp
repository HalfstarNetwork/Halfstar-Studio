// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Tuner — VST3 plugin built with the Halfstar Plugin Kit. The sound goes through untouched.
#include "PitchTracker.h"
#include "halfstar/kit/Vst3Plugin.h"

namespace halfstar::plugins {

namespace TunerP { enum { Reference, Mute, Count }; }

static const kit::ParamTable& table() {
    using namespace kit;
    static const ParamTable t = { P("A is", 415, 466, 440, Kind::Linear, "Hz", "Tuner"), B("Mute", false, "Tuner") };
    return t;
}

class Tuner : public kit::Processor {
    tuner::PitchTracker tracker;
    float sr = 48000, key = 0, hold = 0, open = 1;
    int seen = 0;       // times in a row that another note was found: one alone is a slip

public:
    void prepare(float s) override { sr = s; tracker.prepare(s); reset(); }
    void reset() override { tracker.reset(); key = hold = 0; seen = 0; open = 1; }
    // The key, 69 for A 440 Hz, with its decimals. As a meter goes up to 48, 3/8 of it
    float meter() const override { return key * 0.375f; }
    void process(float* L, float* R, int n, const float* p, const kit::ProcessContext&, const kit::NoteEvent*, int) override {
        using namespace TunerP;
        tracker.process(L, R, n);
        const float time = float(n) / sr, hz = tracker.hz();
        if (hz > 0) {
            const float now = 69 + 12 * std::log2(hz / p[Reference]);
            hold = 0.7f;
            if (key > 0 && std::abs(now - key) < 0.6f) { key += (now - key) * (1 - std::exp(-time / 0.09f)); seen = 0; }
            else if (key <= 0 || ++seen > int(0.06f / time)) { key = now; seen = 0; }
        } else if ((hold -= time) <= 0) key = 0;
        const float to = p[Mute] >= 0.5f ? 0.f : 1.f, step = 1 / (0.01f * sr);
        if (open != to || to < 1) for (int i = 0; i < n; ++i) {
            open = to > open ? std::min(to, open + step) : std::max(to, open - step);
            L[i] *= open;
            R[i] *= open;
        }
    }
};

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar Tuner", "Fx|Analyzer", { 0x2E94B7D1, 0x7C03426A, 0xA1F85E3B, 0x60D92C17 }, false, false, "Note",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::plugins::table(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::plugins::Tuner()); } } })
