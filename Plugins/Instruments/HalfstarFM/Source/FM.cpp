// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar FM — VST3 plugin built with the Halfstar Plugin Kit.
#include "halfstar/kit/Dsp.h"
#include "halfstar/kit/Vst3Plugin.h"

#include <array>

namespace halfstar::plugins {

using namespace halfstar::dsp;

namespace FmP { enum { Algorithm, Feedback,
                       R1, L1, R2, L2, D2, R3, L3, D3, R4, L4, D4,
                       PitchAmount, PitchDecay, WobbleRate, WobbleAmount, Drive, Cutoff,
                       Attack, Decay, Sustain, Release, Detune, Glide, Mono, Volume, Count }; }

static const kit::ParamTable& table() {
    using namespace kit;
    static const ParamTable t = {
        C("Algorithm", { "Stack 4>3>2>1", "Two pairs", "Three on one", "Pair + two sines", "Organ (4 sines)" }, 1, "Operators"),
        P("Feedback", 0, 1, 0, Kind::Linear, "%", "Operators"),
        P("Ratio 1", 0.25f, 16, 1, Kind::Linear, "x", "Operator 1"),
        P("Level 1", 0, 1, 1, Kind::Linear, "%", "Operator 1"),
        P("Ratio 2", 0.25f, 16, 1, Kind::Linear, "x", "Operator 2"),
        P("Level 2", 0, 1, 0.4f, Kind::Linear, "%", "Operator 2"),
        P("Decay 2", 0.01f, 8, 1, Kind::Log, "s", "Operator 2"),
        P("Ratio 3", 0.25f, 16, 1, Kind::Linear, "x", "Operator 3"),
        P("Level 3", 0, 1, 0.7f, Kind::Linear, "%", "Operator 3"),
        P("Decay 3", 0.01f, 8, 1, Kind::Log, "s", "Operator 3"),
        P("Ratio 4", 0.25f, 16, 14, Kind::Linear, "x", "Operator 4"),
        P("Level 4", 0, 1, 0.2f, Kind::Linear, "%", "Operator 4"),
        P("Decay 4", 0.01f, 8, 0.2f, Kind::Log, "s", "Operator 4"),
        P("Pitch drop", 0, 36, 0, Kind::Linear, "st", "Movement"),
        P("Drop time", 0.005f, 0.5f, 0.05f, Kind::Log, "s", "Movement"),
        C("Wobble", { "Off", "1/2", "1/4", "1/8", "1/8 triplet", "1/16" }, 0, "Movement"),
        P("Wobble depth", 0, 1, 0.7f, Kind::Linear, "%", "Movement"),
        P("Drive", 0, 1, 0, Kind::Linear, "%", "Output"),
        P("Cutoff", 40, 20000, 20000, Kind::Log, "Hz", "Output"),
        P("Attack", 0.001f, 4, 0.002f, Kind::Log, "s", "Envelope"),
        P("Decay", 0.01f, 8, 1.5f, Kind::Log, "s", "Envelope"),
        P("Sustain", 0, 1, 0.3f, Kind::Linear, "%", "Envelope"),
        P("Release", 0.005f, 6, 0.25f, Kind::Log, "s", "Envelope"),
        P("Detune", 0, 30, 4, Kind::Linear, "ct", "Output"),
        P("Glide", 0.001f, 0.5f, 0.001f, Kind::Log, "s", "Output"),
        B("Mono", false, "Output"),
        P("Volume", 0, 1, 0.7f, Kind::Linear, "%", "Output"),
    };
    return t;
}

class FmInstrument : public kit::InstrumentProcessor {
    static constexpr int kVoices = 16;
    struct Voice {
        bool active = false, held = false;
        int tag = 0;
        float velocity = 1, pitch = 60, target = 60, drop = 0;
        double phase[2][4] = {};     // left and right copies, slightly detuned
        float env[4] = {}, last[2][2] = {};
        Adsr amp;
        Svf filter[2];
        float side[2] = { 1, 1 };       // the pan of the note
        unsigned age = 0;
    };
    std::array<Voice, kVoices> m_voices;
    std::vector<std::pair<int, float>> m_held;
    unsigned m_age = 0;
    double m_wobble = 0;

    void start(Voice& v, const kit::NoteEvent& e) {
        using namespace FmP;
        if (!v.active) {
            v.amp.kill();
            for (auto& c : v.phase) for (auto& ph : c) ph = 0;
            v.last[0][0] = v.last[0][1] = v.last[1][0] = v.last[1][1] = 0;
            v.filter[0].reset(); v.filter[1].reset();
        }
        v.active = v.held = true;
        v.velocity = e.velocity;
        panGains(e.pan, v.side[0], v.side[1]);
        v.drop = 1;
        for (float& x : v.env) x = 1;
        v.amp.setup(m_sr, m_p[Attack], m_p[Decay], m_p[Sustain], m_p[Release]);
        v.amp.gate(true);
    }

public:
    FmInstrument() { m_held.reserve(64); }
    void reset() override {
        for (auto& v : m_voices) v = {};
        m_age = 0;
        m_held.clear();
        m_wobble = 0;
    }

protected:
    void noteOn(const kit::NoteEvent& e) override {
        using namespace FmP;
        Voice* v = &m_voices[0];
        if (m_p[Mono] >= 0.5f) {
            const bool legato = v->active && !m_held.empty();
            if (m_held.size() < m_held.capacity()) m_held.push_back({ e.voiceTag, e.pitch() });
            if (!legato || !(m_p[Glide] > 0.002f || e.slide)) v->pitch = e.pitch();
            v->target = e.pitch();
            v->tag = e.voiceTag;
            if (!legato) start(*v, e);
            return;
        }
        v = nullptr;
        for (auto& c : m_voices) if (!c.active) { v = &c; break; }
        if (!v) { v = &m_voices[0]; for (auto& c : m_voices) if (c.age < v->age) v = &c; }
        v->pitch = v->target = e.pitch();
        v->tag = e.voiceTag;
        v->age = ++m_age;
        start(*v, e);
    }
    void noteOff(const kit::NoteEvent& e) override {
        // Whatever Mono says now: it may have been turned, or another preset chosen, since the note began
        std::erase_if(m_held, [&](const auto& h) { return h.first == e.voiceTag; });
        for (auto& v : m_voices) {
            if (!v.active || !v.held || v.tag != e.voiceTag) continue;
            if (&v == &m_voices[0] && m_p && m_p[FmP::Mono] >= 0.5f && !m_held.empty()) {       // back to the key that is still down
                v.tag = m_held.back().first;
                v.target = m_held.back().second;
            } else { v.held = false; v.amp.gate(false); }
        }
    }
    void render(float* L, float* R, int n) override {
        using namespace FmP;
        const float* p = m_p;
        const int algorithm = int(p[Algorithm]);
        const float ratio[4] = { p[R1], p[R2], p[R3], p[R4] };
        // modulation depth grows quickly near the top of the knob
        const float index[4] = { 0, p[L2] * p[L2] * 1.6f, p[L3] * p[L3] * 1.6f, p[L4] * p[L4] * 1.6f };
        const float decay[4] = { 0, std::exp(-4.6f / (p[D2] * m_sr)), std::exp(-4.6f / (p[D3] * m_sr)), std::exp(-4.6f / (p[D4] * m_sr)) };
        const float dropDecay = std::exp(-4.6f / (p[PitchDecay] * m_sr));
        const float glide = std::exp(-1.f / std::max(1.f, p[Glide] * m_sr));
        const float feedback = p[Feedback] * 0.35f;
        const float drive = 1.f + p[Drive] * 9.f, driveGain = 1.f / (1.f + p[Drive] * 0.5f);
        const float volume = p[Volume] * p[Volume] * (p[Mono] >= 0.5f ? 1.3f : 0.6f); // one voice has the room of a chord
        const bool filtered = p[Cutoff] < 19900.f;
        static const float wobbleBeats[] = { 0, 2, 1, 0.5f, 1.f / 3.f, 0.25f };
        const float wobbleLength = wobbleBeats[std::clamp(int(p[WobbleRate]), 0, 5)];
        const double beatsPerSample = m_ctx->bpm / 60.0 / m_sr;
        if (wobbleLength > 0 && m_ctx->playing) m_wobble = m_ctx->ppqPosition / wobbleLength; // stays on the beat
        const double wobbleStart = m_wobble;

        for (auto& v : m_voices) {
            if (!v.active) continue;
            double inc[2] = {};
            float wobble = 1.f;
            for (int i = 0; i < n; ++i) {
                v.pitch = v.target + (v.pitch - v.target) * glide;
                if ((i & 7) == 0) {
                    const float key = v.pitch + p[PitchAmount] * v.drop + bend();
                    inc[0] = midiToHz(key - p[Detune] * 0.005f) / m_sr;
                    inc[1] = midiToHz(key + p[Detune] * 0.005f) / m_sr;
                    if (wobbleLength > 0) {
                        const double at = wobbleStart + i * beatsPerSample / wobbleLength;
                        wobble = 1.f - p[WobbleAmount] * (0.5f + 0.5f * std::cos(float(at - std::floor(at)) * TWO_PI));
                    }
                    if (filtered) for (auto& f : v.filter) f.set(m_sr, p[Cutoff] * (wobbleLength > 0 ? 0.15f + 0.85f * wobble : 1.f), 0.2f);
                }
                v.drop *= dropDecay;
                for (int o = 1; o < 4; ++o) v.env[o] *= decay[o];
                const float amp = v.amp.next();
                const float bright = (0.4f + 0.6f * v.velocity) * wobble;
                float out[2];
                for (int c = 0; c < 2; ++c) {
                    auto osc = [&](int o, float mod) { return fastSine(float(v.phase[c][o]) + mod); };
                    const float self = (v.last[c][0] + v.last[c][1]) * 0.5f * feedback;
                    const float raw = osc(3, self);
                    v.last[c][1] = v.last[c][0];
                    v.last[c][0] = raw;
                    const float m4 = raw * index[3] * v.env[3] * bright;
                    float s;
                    switch (algorithm) {
                    case 0: s = osc(0, osc(1, osc(2, m4) * index[2] * v.env[2] * bright) * index[1] * v.env[1] * bright) * p[L1]; break;
                    case 1: s = 0.6f * (osc(0, osc(1, 0) * index[1] * v.env[1] * bright) * p[L1] + osc(2, m4) * p[L3] * (0.3f + 0.7f * v.env[2])); break;
                    case 2: s = osc(0, (osc(1, 0) * index[1] * v.env[1] + osc(2, 0) * index[2] * v.env[2]) * bright + m4) * p[L1]; break;
                    case 3: s = 0.5f * (osc(0, m4) * p[L1] + osc(1, 0) * p[L2] * v.env[1] + osc(2, 0) * p[L3] * v.env[2]); break;
                    default: s = 0.4f * (osc(0, self) * p[L1] + osc(1, 0) * p[L2] + osc(2, 0) * p[L3] + raw * p[L4] * v.env[3]); break;
                    }
                    out[c] = s;
                    for (int o = 0; o < 4; ++o) {
                        v.phase[c][o] += inc[c] * ratio[o];
                        if (v.phase[c][o] >= 1.0) v.phase[c][o] -= std::floor(v.phase[c][o]);
                    }
                }
                for (int c = 0; c < 2; ++c) {
                    float x = out[c] * amp;
                    if (p[Drive] > 0.f) x = std::tanh(x * drive) * driveGain;
                    if (filtered) x = v.filter[c].process(x);
                    (c ? R : L)[i] += x * volume * (0.3f + 0.7f * v.velocity) * v.side[c];
                }
                if (!v.amp.active()) { v.active = false; break; }
            }
        }
        if (wobbleLength > 0 && !m_ctx->playing) m_wobble = std::fmod(wobbleStart + n * beatsPerSample / wobbleLength, 1.0);
    }
};

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar FM", "Instrument|Synth", { 0xC02C0BD5, 0xE3545146, 0x5F49D7F8, 0xA1CD8942 }, true, false, "",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::plugins::table(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::plugins::FmInstrument()); } } })
