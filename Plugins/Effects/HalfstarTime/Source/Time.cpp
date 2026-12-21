// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Time — VST3 plugin built with the Halfstar Plugin Kit.
#include "halfstar/kit/Dsp.h"
#include "halfstar/kit/Vst3Plugin.h"

#include <array>

namespace halfstar::plugins {

namespace TimeP { enum { Mode, Length, Slice, Fade, Mix, Count }; }

static const kit::ParamTable& table() {
    using namespace kit;
    static const ParamTable t = {
        C("Mode", { "Half-time", "Stutter", "Reverse", "Tape stop" }, 0, "Time"),
        C("Length", { "1 beat", "2 beats", "1 bar", "2 bars" }, 2, "Time"),
        C("Slice", { "1/4", "1/8", "1/16", "1/32" }, 2, "Time"),
        P("Fade", 0.001f, 0.05f, 0.008f, Kind::Log, "s", "Output"),
        P("Mix", 0, 1, 1, Kind::Linear, "%", "Output"),
    };
    return t;
}

// The input is recorded over one cycle (Length) and read back at another speed or place
class TimeEffect : public kit::Processor {
    static constexpr double kMaxBeats = 8.0;
    std::array<std::vector<float>, 2> cur[2];  // [bank][channel]: this cycle and the previous one
    int bank = 0;
    int recorded = 0, previous = 0;            // samples held by each cycle
    double lastPos = -1;

    static float read(const std::vector<float>& b, double at, int size) {
        if (at < 0 || at >= size - 1) return 0.f;
        const int i = int(at);
        const float f = float(at - i);
        return b[size_t(i)] + (b[size_t(i + 1)] - b[size_t(i)]) * f;
    }

public:
    void prepare(float sr) override {
        // two bars at 40 BPM, the slowest tempo of the app
        const size_t size = size_t(sr * kMaxBeats * 60.0 / 40.0) + 16;
        for (auto& b : cur) for (auto& c : b) c.assign(size, 0.f);
        reset();
    }
    void reset() override { recorded = previous = 0; lastPos = -1; }
    void process(float* L, float* R, int n, const float* p, const kit::ProcessContext& ctx, const kit::NoteEvent*, int) override {
        using namespace TimeP;
        if (!ctx.playing) { reset(); return; }
        static const double lengths[] = { 1, 2, 4, 8 };
        static const double slices[] = { 1, 0.5, 0.25, 0.125 };
        const double beats = lengths[std::clamp(int(p[Length]), 0, 3)];
        const double perBeat = ctx.sampleRate * 60.0 / std::max(20.0, ctx.bpm);
        const double cycle = std::min(beats * perBeat, double(cur[0][0].size() - 2));
        const double slice = std::min(cycle, slices[std::clamp(int(p[Slice]), 0, 3)] * perBeat);
        const double fade = std::max(8.0, double(p[Fade]) * ctx.sampleRate);
        const int mode = int(p[Mode]);
        for (int i = 0; i < n; ++i) {
            const double beat = ctx.ppqPosition + i / perBeat;
            const double pos = std::min(cycle, (beat - std::floor(beat / beats) * beats) * perBeat);
            if (pos < lastPos || lastPos < 0) { // a new cycle starts (or the song jumped)
                previous = recorded;
                bank ^= 1;
                // joined in the middle of a cycle: nothing was recorded before this point
                recorded = std::min(int(pos), int(cur[0][0].size()) - 1);
                for (auto& c : cur[bank]) std::fill_n(c.begin(), recorded, 0.f);
            }
            lastPos = pos;
            auto& now = cur[bank];
            if (recorded < int(now[0].size())) { now[0][size_t(recorded)] = L[i]; now[1][size_t(recorded)] = R[i]; ++recorded; }

            double at = pos, segment = cycle, inSegment = pos;
            float gain = 1.f;
            int from = bank, size = recorded;
            switch (mode) {
            case 0: at = pos * 0.5; break;
            case 1: inSegment = std::fmod(pos, slice); at = inSegment; segment = slice; break;
            case 2: from = bank ^ 1; size = previous; at = double(previous) - 2.0 - pos; break;
            default: {
                // slows down to a halt over the last half of the cycle
                const double half = cycle * 0.5;
                if (pos > half) {
                    const double t = (pos - half) / half;
                    at = half + half * (t - 0.5 * t * t);
                    gain = float(1.0 - t * t);
                }
                break;
            }
            }
            // short fades hide the jumps between segments
            if (mode != 3) gain = float(std::min({ 1.0, inSegment / fade, std::max(0.0, segment - inSegment) / fade }));
            const float mix = p[Mix];
            L[i] = L[i] * (1.f - mix) + read(cur[from][0], at, size) * gain * mix;
            R[i] = R[i] * (1.f - mix) + read(cur[from][1], at, size) * gain * mix;
        }
    }
};

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar Time", "Fx|Delay", { 0x28C5D191, 0x9AC76586, 0x36C9A6C9, 0x2FD4D61F }, false, false, "",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::plugins::table(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::plugins::TimeEffect()); } } })
