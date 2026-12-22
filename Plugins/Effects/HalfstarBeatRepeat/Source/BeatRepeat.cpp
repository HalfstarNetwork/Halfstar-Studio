// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Beat Repeat — VST3 plugin built with the Halfstar Plugin Kit.
//
// At the end of every few beats, or as long as it is held, the sound is caught: its first slice is
// heard as it comes and kept, then played again in place of what follows. Everything is counted from
// the beats of the song, so that it falls on the grid wherever the song starts.
#include "halfstar/kit/Dsp.h"
#include "halfstar/kit/Vst3Plugin.h"

#include <array>
#include <cmath>
#include <cstdint>

namespace halfstar::plugins {

namespace RepeatP { enum { Hold, Every, Lasts, Earlier, Chance, Slice, Vary, Backwards, Pitch, Fade, Mix, Count }; }

static const kit::ParamTable& table() {
    using namespace kit;
    static const ParamTable t = {
        B("Hold", false, "When"),
        C("Every", { "1 beat", "2 beats", "4 beats", "8 beats", "16 beats" }, 2, "When"),
        C("Lasts", { "1/4 beat", "1/2 beat", "1 beat", "2 beats", "4 beats" }, 2, "When"),
        P("Earlier", 0, 15, 0, Kind::Int, "steps", "When"),
        P("Chance", 0, 1, 1, Kind::Linear, "%", "When"),
        C("Slice", { "1/4", "1/8", "1/8 triplet", "1/16", "1/16 triplet", "1/32", "1/64" }, 3, "Repeats"),
        P("Vary", 0, 1, 0, Kind::Linear, "%", "Repeats"),
        P("Backwards", 0, 1, 0, Kind::Linear, "%", "Repeats"),
        P("Pitch", -12, 12, 0, Kind::Linear, "st", "Repeats"),
        P("Fade away", 0, 1, 0, Kind::Linear, "%", "Repeats"),
        P("Mix", 0, 1, 1, Kind::Linear, "%", "Repeats"),
    };
    return t;
}

class BeatRepeat : public kit::Processor {
    static constexpr double LONGEST = 1.0;      // beats in a slice
    static constexpr double SLOWEST = 30.0;     // beats per minute
    std::array<std::vector<float>, 2> kept;
    int filled = 0;             // samples of the slice that are kept
    bool on = false, byHand = false;
    double start = 0, until = 0;    // beats: of the slice that is heard, of the end
    double slice = 0.25;        // its length
    int turn = 0;               // which one it is; 0: the sound itself, while it is kept
    double last = 0;            // the beat of the sample before
    bool known = false;         // there was one
    uint32_t caught = 0;        // how many since the beginning: each one is drawn differently
    float inside = 0;           // 0 the sound as it comes, 1 the repeats

    // 0..1, always the same for the same numbers
    static float draw(uint32_t a, uint32_t b) {
        uint32_t h = a * 2654435761u ^ (b + 1) * 2246822519u;
        h = (h ^ (h >> 15)) * 3266489917u;
        h = (h ^ (h >> 13)) * 668265263u;
        h ^= h >> 16;
        return float(h >> 8) * (1.f / 16777216.f);
    }
    float at(size_t side, double place) const {
        const int i = int(place);
        if (i < 0 || i + 1 >= filled) return i >= 0 && i < filled ? kept[side][size_t(i)] : 0.f;
        const float f = float(place - i);
        return kept[side][size_t(i)] + (kept[side][size_t(i + 1)] - kept[side][size_t(i)]) * f;
    }
    void begin(double beat, double end, double length, bool hand) {
        on = true;
        byHand = hand;
        start = beat;
        until = end;
        slice = length;
        turn = 0;
        filled = 0;
        ++caught;
    }

public:
    void prepare(float sr) override {
        for (auto& side : kept) side.assign(size_t(double(sr) * LONGEST * 60.0 / SLOWEST) + 16, 0.f);
        reset();
    }
    void reset() override {
        filled = 0;
        on = known = false;
        caught = 0;
        inside = 0;
    }
    void process(float* L, float* R, int n, const float* p, const kit::ProcessContext& ctx, const kit::NoteEvent*, int) override {
        using namespace RepeatP;
        static constexpr double everies[] = { 1, 2, 4, 8, 16 }, lengths[] = { 0.25, 0.5, 1, 2, 4 };
        static constexpr double slices[] = { 1, 0.5, 1 / 3.0, 0.25, 1 / 6.0, 0.125, 0.0625 };
        const auto choice = [&](int param, int count) { return size_t(std::clamp(int(p[param]), 0, count - 1)); };
        const double every = everies[choice(Every, 5)], lasts = std::min(every, lengths[choice(Lasts, 5)]), wanted = slices[choice(Slice, 7)];
        const double perSample = std::max(SLOWEST, ctx.bpm) / 60.0 / ctx.sampleRate, perBeat = 1 / perSample;
        // Where it begins, in each of them
        double place = std::fmod(every - lasts - 0.25 * std::round(p[Earlier]), every);
        if (place < 0) place += every;
        // At least two in the time there is
        const double length = p[Hold] >= 0.5f ? wanted : std::min(wanted, lasts / 2);
        const bool held = p[Hold] >= 0.5f;
        const float slide = 1.f / std::max(1.f, 0.002f * ctx.sampleRate);
        for (int i = 0; i < n; ++i) {
            const double beat = ctx.ppqPosition + i * perSample, close = 0.5 * perSample;
            // The song stopped, or jumped: what was caught belongs to another place
            if (!ctx.playing || (known && std::abs(beat - last - perSample) > 0.01)) on = false;
            const double before = known && ctx.playing && beat >= last ? last : beat - perSample;
            last = beat;
            known = ctx.playing;
            if (on && (byHand ? !held : beat >= until - close)) on = false;
            if (ctx.playing && !on) {
                // A place on the grid that was reached with this sample
                const auto reached = [&](double grid, double offset) {
                    const double line = std::floor((beat + close - offset) / grid) * grid + offset;
                    return line > before + close ? line : -1.0;
                };
                if (held) {
                    if (const double line = reached(wanted, 0); line >= 0) begin(line, 0, wanted, true);
                } else if (const double line = reached(every, place); line >= 0 && draw(uint32_t(std::llround(line * 4)), caught + 7919u) < p[Chance]) begin(line, line + lasts, length, false);
                else if (line >= 0) ++caught;
            }

            float wetL = L[i], wetR = R[i];
            if (on) {
                // The next slice: another length is taken there, so that a roll can speed up while it is held
                while (beat >= start + slice - close) { start += slice; slice = length; ++turn; }
                double in = std::clamp((beat - start) / slice, 0.0, 1.0), part = slice;
                const double soft = 0.002 * ctx.sampleRate, sharp = 0.0003 * ctx.sampleRate;
                if (turn == 0) {
                    if (filled < int(kept[0].size())) {
                        kept[0][size_t(filled)] = L[i];
                        kept[1][size_t(filled)] = R[i];
                        ++filled;
                    }
                    const double left = (1 - in) * slice * perBeat;     // as the end of the others
                    if (left < soft) { const float g = 1 - p[Mix] * float(1 - left / soft); L[i] *= g; R[i] *= g; }
                } else {
                    // Some of them are cut again, in two, three or four
                    if (draw(caught, uint32_t(turn) * 3) < p[Vary]) {
                        const int cut = 2 + int(draw(caught, uint32_t(turn) * 3 + 1) * 2.999f);
                        in = in * cut - std::floor(in * cut);
                        part /= cut;
                    }
                    const double samples = part * perBeat, whole = std::max(1.0, double(filled)), old = in * samples, left = samples - old;
                    double where = old * std::exp2(double(p[Pitch]) * turn / 12.0);
                    where -= std::floor(where / whole) * whole;     // higher, it is shorter: it goes round
                    if (draw(caught, uint32_t(turn) * 3 + 2) < p[Backwards]) where = std::max(0.0, std::min(whole, samples) - 1 - where);
                    // Its beginning stays sharp, its end does not click
                    const float gain = std::pow(1.f - 0.6f * p[Fade], float(turn)) * float(std::min({ 1.0, (old + 1) / (sharp + 1), left / soft }));
                    wetL = at(0, where) * gain;
                    wetR = at(1, where) * gain;
                }
            }
            // The first slice is the sound itself: nothing to melt there
            const bool repeats = on && turn > 0;
            inside = repeats ? 1.f : std::max(0.f, inside - slide);
            const float wet = p[Mix], dry = repeats ? 1.f - wet : 1.f - wet * inside;
            if (repeats) {
                L[i] = L[i] * dry + wetL * wet;
                R[i] = R[i] * dry + wetR * wet;
            } else if (inside > 0) {
                L[i] *= dry;        // the sound comes back
                R[i] *= dry;
            }
        }
    }
};

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar Beat Repeat", "Fx|Delay", { 0x52255028, 0x004CE16B, 0xD9F86C84, 0xB676BBC8 }, false, false, "",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::plugins::table(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::plugins::BeatRepeat()); } } })
