// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Macro — VST3 plugin built with the Halfstar Plugin Kit.
// Synthesis engines: Plaits by Emilie Gillet, MIT license, see Plugins/SDK/ThirdParty/mutable.
#include "halfstar/kit/Dsp.h"
#include "halfstar/kit/Vst3Plugin.h"

#include "plaits/dsp/engine/additive_engine.h"
#include "plaits/dsp/engine/chord_engine.h"
#include "plaits/dsp/engine/fm_engine.h"
#include "plaits/dsp/engine/grain_engine.h"
#include "plaits/dsp/engine/modal_engine.h"
#include "plaits/dsp/engine/particle_engine.h"
#include "plaits/dsp/engine/string_engine.h"
#include "plaits/dsp/engine/swarm_engine.h"
#include "plaits/dsp/engine/virtual_analog_engine.h"
#include "plaits/dsp/engine/waveshaping_engine.h"
#include "plaits/dsp/engine/wavetable_engine.h"
#include "plaits/dsp/engine2/chiptune_engine.h"
#include "plaits/dsp/engine2/phase_distortion_engine.h"
#include "plaits/dsp/engine2/string_machine_engine.h"
#include "plaits/dsp/engine2/virtual_analog_vcf_engine.h"
#include "plaits/dsp/engine2/wave_terrain_engine.h"

#include <array>
#include <memory>

namespace halfstar::plugins {

using namespace halfstar::dsp;

namespace MacroP { enum { Model, Harmonics, Timbre, Morph, Octave, EnvTimbre, EnvMorph, EnvDecay, LfoRate, LfoTimbre,
                          Cutoff, Resonance, Attack, Decay, Sustain, Release, Width, Glide, Mono, Volume, Count }; }

// plaits::Engine has no virtual destructor: a shared_ptr remembers the real type to destroy
using EnginePtr = std::shared_ptr<plaits::Engine>;

struct ModelSpec {
    const char* name;
    bool plucked;     // the engine has its own envelope, started by the note
    float gain;
    EnginePtr (*create)();
};
template <class T> static EnginePtr make() { return std::make_shared<T>(); }

static const ModelSpec kModels[] = {
    { "Analog pair", false, 0.8f, make<plaits::VirtualAnalogEngine> },
    { "Analog filter", false, 1.0f, make<plaits::VirtualAnalogVCFEngine> },
    { "Waveshaper", false, 0.7f, make<plaits::WaveshapingEngine> },
    { "FM", false, 0.6f, make<plaits::FMEngine> },
    { "Formant", false, 0.7f, make<plaits::GrainEngine> },
    { "Additive organ", false, 0.8f, make<plaits::AdditiveEngine> },
    { "Wavetable", false, 0.6f, make<plaits::WavetableEngine> },
    { "Chords", false, 0.8f, make<plaits::ChordEngine> },
    { "Phase distortion", false, 0.7f, make<plaits::PhaseDistortionEngine> },
    { "Wave terrain", false, 0.7f, make<plaits::WaveTerrainEngine> },
    { "String machine", false, 0.8f, make<plaits::StringMachineEngine> },
    { "Chiptune", false, 0.5f, make<plaits::ChiptuneEngine> },
    { "Swarm", false, 0.9f, make<plaits::SwarmEngine> },
    { "Particles", false, 0.9f, make<plaits::ParticleEngine> },
    { "Plucked string", true, 0.9f, make<plaits::StringEngine> },
    { "Struck bell", true, 0.9f, make<plaits::ModalEngine> },
};
constexpr int kModelCount = int(std::size(kModels));

static const kit::ParamTable& table() {
    using namespace kit;
    static const ParamTable t = [] {
        std::vector<std::string> names;
        for (const auto& m : kModels) names.push_back(m.name);
        return ParamTable {
            C("Model", names, 0, "Sound"),
            P("Tone", 0, 1, 0.5f, Kind::Linear, "%", "Sound"),
            P("Shape", 0, 1, 0.5f, Kind::Linear, "%", "Sound"),
            P("Morph", 0, 1, 0.5f, Kind::Linear, "%", "Sound"),
            P("Octave", -3, 3, 0, Kind::Int, "oct", "Sound"),
            P("Env > shape", -1, 1, 0, Kind::Linear, "%", "Movement"),
            P("Env > morph", -1, 1, 0, Kind::Linear, "%", "Movement"),
            P("Env decay", 0.02f, 5, 0.4f, Kind::Log, "s", "Movement"),
            P("LFO rate", 0.05f, 12, 0.5f, Kind::Log, "Hz", "Movement"),
            P("LFO > shape", 0, 1, 0, Kind::Linear, "%", "Movement"),
            P("Cutoff", 40, 20000, 20000, Kind::Log, "Hz", "Filter"),
            P("Resonance", 0, 1, 0, Kind::Linear, "%", "Filter"),
            P("Attack", 0.001f, 4, 0.003f, Kind::Log, "s", "Envelope"),
            P("Decay", 0.01f, 8, 0.8f, Kind::Log, "s", "Envelope"),
            P("Sustain", 0, 1, 0.7f, Kind::Linear, "%", "Envelope"),
            P("Release", 0.005f, 6, 0.3f, Kind::Log, "s", "Envelope"),
            P("Width", 0, 1, 0.4f, Kind::Linear, "%", "Output"),
            P("Glide", 0.001f, 0.5f, 0.001f, Kind::Log, "s", "Output"),
            B("Mono", false, "Output"),
            P("Volume", 0, 1, 0.7f, Kind::Linear, "%", "Output"),
        };
    }();
    return t;
}

class MacroInstrument : public kit::InstrumentProcessor {
    static constexpr int kVoices = 8;
    static constexpr int kBlock = int(plaits::kBlockSize);
    struct Voice {
        std::array<EnginePtr, kModelCount> engines;
        std::vector<char> memory = std::vector<char>(32768);
        bool active = false, trigger = false, held = false;
        int model = -1, tag = 0, key = 60;
        float velocity = 1, pitch = 60, target = 60, modEnv = 0;
        float left = 1, right = 1;
        Adsr amp;
        Svf filter[2];
        unsigned age = 0;
        float out[plaits::kMaxBlockSize], aux[plaits::kMaxBlockSize];
    };
    std::array<Voice, kVoices> m_voices;
    std::vector<std::pair<int, float>> m_held; // mono: notes still down (tag, key)
    unsigned m_age = 0;
    // The engines draw their noise from one place: each instrument brings its own numbers there while it
    // works, since several of them may be computed at the same time
    static constexpr uint32_t kSeed = 0x21;
    uint32_t m_random = kSeed;
    struct Draws {
        uint32_t& own;
        explicit Draws(uint32_t& state) : own(state) { stmlib::Random::Seed(own); }
        ~Draws() { own = stmlib::Random::state(); }
    };
    double m_lfo = 0;
    std::array<float, plaits::kMaxBlockSize> m_mixL {}, m_mixR {};
    int m_ready = 0, m_pos = 0; // the engines work in small fixed blocks

    void setModel(Voice& v, int model) {
        if (v.model == model) return;
        v.model = model;
        const Draws draws(m_random);
        // All the engines of a voice share its memory: the one that starts sets it up again
        stmlib::BufferAllocator alloc(v.memory.data(), v.memory.size());
        v.engines[size_t(model)]->Init(&alloc);
        v.engines[size_t(model)]->LoadUserData(nullptr);
        v.engines[size_t(model)]->Reset();
    }
    void setupEnvelope(Voice& v) {
        using namespace MacroP;
        // plucked engines decay on their own: only the attack and release apply
        const bool plucked = kModels[v.model].plucked;
        v.amp.setup(m_sr, m_p[Attack], m_p[Decay], plucked ? 1.f : m_p[Sustain], m_p[Release]);
    }
    void start(Voice& v, const kit::NoteEvent& e, bool retrigger) {
        v.tag = e.voiceTag;
        v.key = e.key;
        v.target = e.pitch();
        v.held = true;
        v.age = ++m_age;
        if (!retrigger) return;
        setModel(v, std::clamp(int(m_p[MacroP::Model]), 0, kModelCount - 1));
        if (!v.active) { v.amp.kill(); v.filter[0].reset(); v.filter[1].reset(); }
        v.velocity = e.velocity;
        panGains(e.pan, v.left, v.right);
        v.active = v.trigger = true;
        v.modEnv = 1.f;
        setupEnvelope(v);
        v.amp.gate(true);
    }

public:
    MacroInstrument() {
        for (auto& v : m_voices) for (int i = 0; i < kModelCount; ++i) v.engines[size_t(i)] = kModels[i].create();
        m_held.reserve(64);
    }
    void reset() override {
        for (auto& v : m_voices) {
            v.active = v.trigger = v.held = false;
            v.amp.kill();
            v.filter[0].reset(); v.filter[1].reset();
            v.model = -1;           // its engine is set up again
            v.age = 0;
        }
        m_held.clear();
        m_ready = m_pos = 0;
        m_lfo = 0;
        m_age = 0;
        m_random = kSeed;
    }

protected:
    void noteOn(const kit::NoteEvent& e) override {
        using namespace MacroP;
        if (m_p[Mono] >= 0.5f) {
            Voice& v = m_voices[0];
            const bool legato = v.active && !m_held.empty();
            if (m_held.size() < m_held.capacity()) m_held.push_back({ e.voiceTag, e.pitch() });
            if (!legato || !(m_p[Glide] > 0.002f || e.slide)) v.pitch = e.pitch();
            start(v, e, !legato);
            return;
        }
        Voice* v = nullptr;
        for (auto& c : m_voices) if (!c.active) { v = &c; break; }
        if (!v) {
            // steal the oldest released note, or the oldest one
            for (auto& c : m_voices) if (!c.held && (!v || c.age < v->age)) v = &c;
            if (!v) { v = &m_voices[0]; for (auto& c : m_voices) if (c.age < v->age) v = &c; }
        }
        v->pitch = e.pitch();
        start(*v, e, true);
    }
    void noteOff(const kit::NoteEvent& e) override {
        // Whatever Mono says now: it may have been turned, or another preset chosen, since the note began
        std::erase_if(m_held, [&](const auto& h) { return h.first == e.voiceTag; });
        for (auto& v : m_voices) {
            if (!v.active || !v.held || v.tag != e.voiceTag) continue;
            if (&v == &m_voices[0] && m_p && m_p[MacroP::Mono] >= 0.5f && !m_held.empty()) {       // back to the key that is still down
                v.tag = m_held.back().first;
                v.key = int(std::lround(m_held.back().second));
                v.target = m_held.back().second;
            } else { v.held = false; v.amp.gate(false); }
        }
    }
    void render(float* L, float* R, int n) override {
        for (int i = 0; i < n; ++i) {
            if (m_pos >= m_ready) { renderEngines(); m_pos = 0; m_ready = kBlock; }
            L[i] += m_mixL[size_t(m_pos)];
            R[i] += m_mixR[size_t(m_pos)];
            ++m_pos;
        }
    }

private:
    void renderEngines() {
        using namespace MacroP;
        const Draws draws(m_random);
        const float* p = m_p;
        m_mixL.fill(0.f);
        m_mixR.fill(0.f);
        m_lfo += double(p[LfoRate]) * kBlock / m_sr;
        m_lfo -= std::floor(m_lfo);
        const float lfo = std::sin(float(m_lfo) * TWO_PI) * p[LfoTimbre] * 0.5f;
        const float modDecay = std::exp(-4.6f * kBlock / (p[EnvDecay] * m_sr));
        const float glide = std::exp(-float(kBlock) / std::max(1.f, p[Glide] * m_sr));
        // The engines are tuned for 48 kHz (47872 Hz on the original hardware)
        const float tune = 12.f * std::log2(plaits::kCorrectedSampleRate / m_sr);
        const float width = p[Width], volume = p[Volume] * p[Volume] * 0.9f;
        for (auto& v : m_voices) {
            if (!v.active) continue;
            const ModelSpec& model = kModels[v.model];
            v.pitch = v.target + (v.pitch - v.target) * glide;
            plaits::EngineParameters ep;
            ep.trigger = (v.trigger ? plaits::TRIGGER_RISING_EDGE : plaits::TRIGGER_LOW) | (v.held ? plaits::TRIGGER_HIGH : plaits::TRIGGER_LOW);
            ep.note = v.pitch + p[Octave] * 12.f + tune + bend();
            ep.harmonics = std::clamp(p[Harmonics], 0.f, 1.f);
            ep.timbre = std::clamp(p[Timbre] + p[EnvTimbre] * v.modEnv + lfo, 0.f, 1.f);
            ep.morph = std::clamp(p[Morph] + p[EnvMorph] * v.modEnv, 0.f, 1.f);
            ep.accent = v.velocity;
            v.trigger = false;
            v.modEnv *= modDecay;
            bool enveloped = model.plucked;
            v.engines[size_t(v.model)]->Render(ep, v.out, v.aux, size_t(kBlock), &enveloped);
            const float cutoff = p[Cutoff] * (0.5f + 0.5f * v.velocity);
            const bool filtered = p[Cutoff] < 19900.f;
            if (filtered) for (auto& f : v.filter) f.set(m_sr, cutoff, p[Resonance]);
            const float gain = model.gain * volume * (0.3f + 0.7f * v.velocity);
            for (int i = 0; i < kBlock; ++i) {
                const float env = v.amp.next() * gain;
                // main and side output of the model, spread left and right
                float a = std::tanh(v.out[i]), b = std::tanh(v.aux[i]);
                float l = a * (1.f - 0.5f * width) + b * 0.5f * width;
                float r = a * (1.f - 0.5f * width) - b * 0.5f * width;
                if (filtered) { l = v.filter[0].process(l); r = v.filter[1].process(r); }
                m_mixL[size_t(i)] += l * env * v.left;
                m_mixR[size_t(i)] += r * env * v.right;
            }
            if (!v.amp.active()) v.active = false;
        }
    }
};

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar Macro", "Instrument|Synth", { 0xD8BF73A8, 0xC3E6558D, 0x96FCE1EA, 0x5259ACB3 }, true, false, "",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::plugins::table(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::plugins::MacroInstrument()); } } })
