// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Rider — VST3 plugin built with the Halfstar Plugin Kit.
//
// A hand on the fader of a voice: it goes up for the words that are lost and down for those that jump
// out, slowly enough to change nothing else. Between the sentences it stays where it is: breaths and
// noise are not brought up. With another track to listen to, the voice is kept above it.
#include "halfstar/kit/Dsp.h"
#include "halfstar/kit/Vst3Plugin.h"

#include <array>
#include <cmath>

namespace halfstar::plugins {

using namespace halfstar::dsp;

namespace RiderP { enum { Level, Quiet, Up, Down, Speed, Track, Above, Output, Count }; }

static const kit::ParamTable& table() {
    using namespace kit;
    static const ParamTable t = {
        P("Level", -40, -6, -20, Kind::Linear, "dB", "Voice"),
        P("Silence", -70, -20, -45, Kind::Linear, "dB", "Voice"),
        P("Most up", 0, 18, 6, Kind::Linear, "dB", "Fader"),
        P("Most down", 0, 18, 6, Kind::Linear, "dB", "Fader"),
        P("Speed", 30, 3000, 250, Kind::Log, "ms", "Fader"),
        P("Other track", 0, 128, 0, Kind::Int, "track", "Music"),
        P("Above it", -12, 18, 3, Kind::Linear, "dB", "Music"),
        P("Output", -24, 12, 0, Kind::Linear, "dB", "Output"),
    };
    return t;
}

class Rider : public kit::Processor {
    float sr = 48000;
    // How loud it is to an ear: low notes count less
    struct Ear {
        Biquad cut, bright;
        float power = 0;
        void prepare(float sr) { cut.set(Biquad::HighPass, sr, 120, 0.7071f); bright.set(Biquad::HighShelf, sr, 1700, 0.7071f, 4); }
        void reset() { cut.reset(); bright.reset(); power = 0; }
        void hear(float l, float r, float up, float down) {
            l = bright.process(cut.process(l, 0), 0);
            r = bright.process(cut.process(r, 1), 1);
            const float x = 0.5f * (l * l + r * r);
            power += (x - power) * (x > power ? up : down);
        }
        float db() const { return 10 * std::log10(power + 1e-12f); }
    };
    Ear voice, music;
    std::array<std::vector<float>, 2> line;
    int at = 0, late = 0, tick = 0;
    float wanted = 0, fader = 0;            // decibels
    Smoothed gain;
    bool first = true;

public:
    void prepare(float s) override {
        sr = s;
        late = int(sr * 0.03f);
        for (auto& l : line) l.assign(size_t(late), 0.f);
        voice.prepare(sr);
        music.prepare(sr);
        gain.setTime(sr);
        reset();
    }
    void reset() override {
        for (auto& l : line) std::fill(l.begin(), l.end(), 0.f);
        voice.reset();
        music.reset();
        at = tick = 0;
        wanted = fader = 0;
        first = true;
    }
    int latency() const override { return late; }
    void process(float* L, float* R, int n, const float* p, const kit::ProcessContext& ctx, const kit::NoteEvent*, int) override {
        using namespace RiderP;
        const NoDenormals quick;
        const auto per = [&](float seconds) { return 1 - std::exp(-1 / (seconds * sr)); };
        const float up = per(0.04f), down = per(0.12f), slow = per(0.5f), move = 1 - std::exp(-16 / (p[Speed] * 0.001f * sr));
        const bool other = p[Track] >= 0.5f && ctx.sideL;
        gain.target = dbToGain(p[Output] + fader);
        if (first) gain.reset(gain.target);
        first = false;
        for (int i = 0; i < n; ++i) {
            voice.hear(L[i], R[i], up, down);
            if (other) music.hear(ctx.sideL[i], ctx.sideR ? ctx.sideR[i] : ctx.sideL[i], slow, slow);
            if (++tick >= 16) {
                tick = 0;
                const float level = voice.db();
                if (level > p[Quiet]) {
                    // Music that has stopped does not pull the voice down
                    const float under = other ? music.db() : -120.f, to = under > -55 ? under + p[Above] : p[Level];
                    wanted = std::clamp(to - level, -p[Down], p[Up]);
                }
                fader += (wanted - fader) * move;
                gain.target = dbToGain(p[Output] + fader);
            }
            const float g = gain.next(), a = line[0][size_t(at)], b = line[1][size_t(at)];
            line[0][size_t(at)] = L[i];
            line[1][size_t(at)] = R[i];
            if (++at >= late) at = 0;
            L[i] = a * g;
            R[i] = b * g;
        }
    }
};

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar Rider", "Fx|Dynamics", { 0xC8650FD2, 0x1B7E93A4, 0x86F4D27B, 0x5A09E13C }, false, true, "",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::plugins::table(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::plugins::Rider()); } } })
