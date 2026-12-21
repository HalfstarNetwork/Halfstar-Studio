// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Vocoder — VST3 plugin built with the Halfstar Plugin Kit.
#include "halfstar/kit/Dsp.h"
#include "halfstar/kit/Vst3Plugin.h"

#include <array>

namespace halfstar::plugins {

using namespace halfstar::dsp;

namespace VocoderP { enum { Voice, Bands, Formant, Clarity, Consonants, Attack, Release, Output, Mix, Count }; }

static const kit::ParamTable& table() {
    using namespace kit;
    static const ParamTable t = {
        P("Voice (track)", 0, 128, 0, Kind::Int, "track", "Voice"),
        P("Bands", 6, 32, 20, Kind::Int, "", "Voice"),
        P("Formant", -12, 12, 0, Kind::Linear, "st", "Voice"),
        P("Clarity", 0, 1, 0.6f, Kind::Linear, "%", "Voice"),
        P("Consonants", 0, 1, 0.35f, Kind::Linear, "%", "Voice"),
        P("Attack", 0.5f, 50, 3, Kind::Log, "ms", "Movement"),
        P("Release", 5, 500, 35, Kind::Log, "ms", "Movement"),
        P("Output", -24, 24, 0, Kind::Linear, "dB", "Output"),
        P("Mix", 0, 1, 1, Kind::Linear, "%", "Output"),
    };
    return t;
}

// The voice and the sound are cut into the same narrow bands; the level of each band of the voice
// becomes the volume of the same band of the sound
class Vocoder : public kit::Processor {
    static constexpr int MAX_BANDS = 32, STEP = 16;     // samples between two readings of the levels
    static constexpr float LOW = 90.f, HIGH = 9500.f;
    struct Band {
        Biquad voice[2], sound[2];
        float voiceLevel = 0, soundLevel = 0, gain = 0, slope = 0;
    };
    std::array<Band, MAX_BANDS> bands;
    Biquad hiss;
    float sr = 48000, formant = 1e9f, wet = 0;
    int count = 0;

    void tune(int n, float shift) {
        if (n == count && shift == formant) return;
        const float ratio = std::pow(HIGH / LOW, 1.f / float(n - 1)), q = 1.2f * std::sqrt(ratio) / (ratio - 1.f);
        for (int b = 0; b < n; ++b) {
            const float hz = LOW * std::pow(ratio, float(b));
            for (auto& f : bands[size_t(b)].voice) f.set(Biquad::BandPass, sr, hz, q);
            for (auto& f : bands[size_t(b)].sound) f.set(Biquad::BandPass, sr, hz * std::exp2(shift / 12.f), q);
        }
        if (n != count) clear();
        count = n;
        formant = shift;
    }
    void clear() {
        for (auto& b : bands) {
            for (auto& f : b.voice) f.reset();
            for (auto& f : b.sound) f.reset();
            b.voiceLevel = b.soundLevel = b.gain = b.slope = 0;
        }
    }
public:
    void prepare(float s) override { sr = s; count = 0; hiss.set(Biquad::HighPass, sr, 5500, 0.7071f); reset(); }
    void reset() override { clear(); hiss.reset(); wet = 0; }
    void process(float* L, float* R, int n, const float* p, const kit::ProcessContext& ctx, const kit::NoteEvent*, int) override {
        using namespace VocoderP;
        // Without a voice the sound goes through as it is
        const bool speaks = p[Voice] >= 0.5f && ctx.sideL;
        const float target = speaks ? p[Mix] : 0.f;
        if (!speaks && wet < 1e-4f) { wet = 0; return; }
        tune(std::clamp(int(p[Bands] + 0.5f), 6, MAX_BANDS), p[Formant]);
        const float attack = 1.f - std::exp(-1.f / (sr * p[Attack] * 0.001f)), release = 1.f - std::exp(-1.f / (sr * p[Release] * 0.001f));
        const float level = dbToGain(p[Output]) * 6.f, clarity = p[Clarity], consonants = p[Consonants] * dbToGain(p[Output]);
        for (int at = 0; at < n; at += STEP) {
            const int m = std::min(STEP, n - at);
            for (int b = 0; b < count; ++b) {
                Band& x = bands[size_t(b)];
                // Clarity: what the sound lacks in a band is given back, within reason
                const float even = clarity > 0 ? std::pow(std::max(x.soundLevel, 0.004f) * 12.f, -clarity) : 1.f;
                x.slope = (x.voiceLevel * even * level - x.gain) / float(m);
            }
            for (int i = at; i < at + m; ++i) {
                const float voice = speaks ? (ctx.sideL[i] + ctx.sideR[i]) * 0.5f : 0.f;
                float l = 0, r = 0;
                for (int b = 0; b < count; ++b) {
                    Band& x = bands[size_t(b)];
                    const float v = std::abs(x.voice[1].process(x.voice[0].process(voice)));
                    x.voiceLevel += (v - x.voiceLevel) * (v > x.voiceLevel ? attack : release);
                    const float sl = x.sound[1].process(x.sound[0].process(L[i], 0), 0), sr_ = x.sound[1].process(x.sound[0].process(R[i], 1), 1);
                    const float s = std::max(std::abs(sl), std::abs(sr_));
                    x.soundLevel += (s - x.soundLevel) * (s > x.soundLevel ? 0.01f : 0.0005f);
                    x.gain += x.slope;
                    l += sl * x.gain;
                    r += sr_ * x.gain;
                }
                const float s = hiss.process(voice) * consonants;
                wet += (target - wet) * 0.002f;
                L[i] += (softClip(l + s) - L[i]) * wet;
                R[i] += (softClip(r + s) - R[i]) * wet;
            }
        }
    }
};

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar Vocoder", "Fx|Filter", { 0x07E7E05B, 0x563D448D, 0x9DFCFBC0, 0x04BFF88F }, false, true, "",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::plugins::table(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::plugins::Vocoder()); } } })
