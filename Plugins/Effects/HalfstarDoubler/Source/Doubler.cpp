// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Doubler — VST3 plugin built with the Halfstar Plugin Kit.
//
// Nobody sings the same thing twice exactly: each copy is a little late, a little out of tune, and
// both change all the time.
#include "halfstar/kit/Dsp.h"
#include "halfstar/kit/Vst3Plugin.h"

#include <array>

namespace halfstar::plugins {

using namespace halfstar::dsp;

namespace DoublerP { enum { Voices, Detune, Delay, Drift, Width, LowCut, Mix, Count }; }

static const kit::ParamTable& table() {
    using namespace kit;
    static const ParamTable t = {
        P("Voices", 1, 4, 2, Kind::Int, {}, "Copies"),
        P("Detune", 0, 50, 12, Kind::Linear, "ct", "Copies"),
        P("Delay", 5, 80, 22, Kind::Linear, "ms", "Copies"),
        P("Drift", 0, 1, 0.4f, Kind::Linear, "%", "Copies"),
        P("Width", 0, 1, 0.9f, Kind::Linear, "%", "Mix"),
        P("Low cut", 20, 1000, 150, Kind::Log, "Hz", "Mix"),
        P("Mix", 0, 1, 0.45f, Kind::Linear, "%", "Mix"),
    };
    return t;
}

class DoublerEffect : public kit::Processor {
    static constexpr int kVoices = 4;
    static constexpr float kWindow = 0.045f;    // seconds; the pitch is moved by reading the delay faster or slower
    struct Voice { float phase = 0, lfo = 0; Smoothed gain; };
    float sr = 48000;
    DelayLine line;
    Biquad low;
    std::array<Voice, kVoices> voices;
    Smoothed delay;
    bool first = true;
public:
    void prepare(float s) override {
        sr = s;
        line.resize(int(sr * (0.08f * 1.6f + 0.02f + kWindow)) + 16);
        delay.setTime(sr, 0.08f);
        for (Voice& v : voices) v.gain.setTime(sr, 0.03f);
        reset();
    }
    void reset() override {
        line.clear();
        low.reset();
        for (int i = 0; i < kVoices; ++i) { voices[size_t(i)].phase = 0.21f * float(i); voices[size_t(i)].lfo = 0.27f * float(i); }
        first = true;
    }
    void process(float* L, float* R, int n, const float* p, const kit::ProcessContext&, const kit::NoteEvent*, int) override {
        using namespace DoublerP;
        // Left and right, high and low, near and far
        static constexpr float side[kVoices] = { -1, 1, -0.55f, 0.55f }, tune[kVoices] = { 1, -1, -0.6f, 0.7f }, late[kVoices] = { 1, 1.27f, 1.6f, 0.78f };
        static constexpr float speed[kVoices] = { 0.31f, 0.23f, 0.41f, 0.17f };
        const int count = std::clamp(int(p[Voices] + 0.5f), 1, kVoices);
        const float window = kWindow * sr, share = 1.f / std::sqrt(float(count));
        low.set(Biquad::HighPass, sr, p[LowCut], 0.7071f);
        delay.target = p[Delay] * 0.001f * sr;
        for (int v = 0; v < kVoices; ++v) voices[size_t(v)].gain.target = v < count ? share : 0.f;
        if (first) { delay.reset(delay.target); for (Voice& v : voices) v.gain.reset(v.gain.target); first = false; }
        float gl[kVoices], gr[kVoices], step[kVoices];
        for (int v = 0; v < kVoices; ++v) {
            Voice& x = voices[size_t(v)];
            panGains(count == 1 ? 0.f : side[v] * p[Width], gl[v], gr[v]);
            const float cents = p[Detune] * (tune[v] + p[Drift] * 0.8f * fastSine(x.lfo));
            step[v] = (1.f - std::pow(2.f, cents / 1200.f)) / window;
            x.lfo += speed[v] * float(n) / sr;
            x.lfo -= std::floor(x.lfo);
        }
        const float dry = std::min(1.f, 2.f * (1.f - p[Mix])), wet = std::min(1.f, 2.f * p[Mix]);
        for (int i = 0; i < n; ++i) {
            line.push(low.process(0.5f * (L[i] + R[i])));
            const float base = delay.next();
            float l = 0, r = 0;
            for (int v = 0; v < kVoices; ++v) {
                Voice& x = voices[size_t(v)];
                const float g = x.gain.next();
                if (g < 1e-5f) continue;
                x.phase += step[v];
                x.phase -= std::floor(x.phase);
                const float other = x.phase >= 0.5f ? x.phase - 0.5f : x.phase + 0.5f, a = fastSine(0.5f * x.phase);
                // Two readings that take turns: each one jumps back while the other is heard
                const float late_ = base * late[v], y = line.read(late_ + x.phase * window) * a * a + line.read(late_ + other * window) * (1.f - a * a);
                l += y * g * gl[v];
                r += y * g * gr[v];
            }
            L[i] = L[i] * dry + l * wet;
            R[i] = R[i] * dry + r * wet;
        }
    }
};

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar Doubler", "Fx|Modulation", { 0xBA39CA2E, 0x4C7C28BA, 0x7F11153E, 0xBEEEAB69 }, false, false, "",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::plugins::table(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::plugins::DoublerEffect()); } } })
