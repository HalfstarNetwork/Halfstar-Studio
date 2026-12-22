// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Synth — VST3 instrument built with the Halfstar Plugin Kit.
#include "SynthParams.h"
#include "halfstar/kit/Dsp.h"
#include "halfstar/kit/Vst3Plugin.h"

#include <array>
#include <utility>

namespace halfstar::plugins {

using namespace halfstar::dsp;

class SynthInstrument : public kit::InstrumentProcessor {
public:
    void reset() override;
protected:
    void noteOn(const kit::NoteEvent& e) override;
    void noteOff(const kit::NoteEvent& e) override;
    void render(float* L, float* R, int n) override;
private:
    static constexpr int MAX_UNI = 7;
    struct Voice {
        bool active = false;
        int tag = 0, key = 60;
        float vel = 1, curKey = 60, targetKey = 60;
        float left = 1, right = 1;
        dsp::Osc osc1[MAX_UNI], osc2[MAX_UNI];
        float tri1[MAX_UNI] {}, tri2[MAX_UNI] {};
        dsp::Osc sub;
        float subTri = 0;
        dsp::Adsr amp, fenv;
        dsp::Svf filt[2];
        unsigned age = 0;
    };
    std::array<Voice, 16> m_voices;
    dsp::Rng m_rng;
    unsigned m_counter = 0;
    std::vector<std::pair<int, float>> m_monoHeld;
    void setupEnvs(Voice& v);
};

void SynthInstrument::reset() {
    for (auto& v : m_voices) v = {};
    m_monoHeld.clear();
    m_rng = {};
    m_counter = 0;
}

void SynthInstrument::setupEnvs(Voice& v) {
    using namespace SynthP;
    v.amp.setup(m_sr, m_p[Attack], m_p[Decay], m_p[Sustain], m_p[Release]);
    v.fenv.setup(m_sr, m_p[FAttack], m_p[FDecay], m_p[FSustain], m_p[FRelease]);
}

void SynthInstrument::noteOn(const kit::NoteEvent& e) {
    using namespace SynthP;
    const bool mono = m_p[Mono] >= 0.5f;
    if (mono) {
        Voice& v = m_voices[0];
        bool legato = v.active && v.amp.stage != Adsr::Release && !m_monoHeld.empty();
        m_monoHeld.push_back({ e.voiceTag, e.pitch() });
        v.tag = e.voiceTag;
        v.key = e.key;
        v.targetKey = e.pitch();
        if (!legato || !(m_p[Glide] > 0.002f || e.slide)) v.curKey = e.pitch();
        if (!legato) {
            v.vel = e.velocity;
            panGains(e.pan, v.left, v.right);
            setupEnvs(v);
            v.amp.gate(true); v.fenv.gate(true);
            v.active = true;
        }
        return;
    }
    Voice* voice = nullptr;
    for (auto& v : m_voices) if (!v.active) { voice = &v; break; }
    if (!voice) {
        voice = &m_voices[0];
        for (auto& v : m_voices) if (v.age < voice->age) voice = &v;
    }
    Voice& v = *voice;
    v.active = true;
    v.tag = e.voiceTag;
    v.key = e.key;
    v.curKey = v.targetKey = e.pitch();
    v.vel = e.velocity;
    panGains(e.pan, v.left, v.right);
    v.age = ++m_counter;
    for (int u = 0; u < MAX_UNI; ++u) {
        v.osc1[u].phase = std::abs(m_rng.next());
        v.osc2[u].phase = std::abs(m_rng.next());
        v.tri1[u] = v.tri2[u] = 0;
    }
    v.filt[0].reset(); v.filt[1].reset();
    setupEnvs(v);
    v.amp.value = 0; v.fenv.value = 0;
    v.amp.gate(true); v.fenv.gate(true);
}

void SynthInstrument::noteOff(const kit::NoteEvent& e) {
    using namespace SynthP;
    // Whatever Mono says now: it may have been turned, or another preset chosen, since the note began
    std::erase_if(m_monoHeld, [&](const auto& h) { return h.first == e.voiceTag; });
    for (auto& v : m_voices) {
        if (!v.active || v.tag != e.voiceTag) continue;
        if (&v == &m_voices[0] && m_p && m_p[Mono] >= 0.5f && !m_monoHeld.empty()) {       // back to the key that is still down
            v.tag = m_monoHeld.back().first;
            v.key = int(std::lround(m_monoHeld.back().second));
            v.targetKey = m_monoHeld.back().second;
        } else { v.amp.gate(false); v.fenv.gate(false); }
    }
}

void SynthInstrument::render(float* L, float* R, int n) {
    using namespace SynthP;
    if (!m_p) return;
    const float* p = m_p;
    const int w1 = int(p[Wave1]), w2 = int(p[Wave2]);
    const int uni = std::clamp(int(p[Unison]), 1, MAX_UNI);
    const float det = p[Detune], spread = p[Spread];
    const float mix2 = p[Osc2Mix], subAmt = p[Sub], noiseAmt = p[Noise];
    const float glideCoef = std::exp(-1.f / std::max(1.f, p[Glide] * m_sr));
    const float uniNorm = 1.f / std::sqrt(float(uni));

    float uniDet[MAX_UNI], uniPanL[MAX_UNI], uniPanR[MAX_UNI];
    for (int u = 0; u < uni; ++u) {
        float t = uni == 1 ? 0.f : (float(u) / float(uni - 1)) * 2.f - 1.f;
        uniDet[u] = t * det;
        float pan = t * spread;
        uniPanL[u] = std::sqrt(0.5f * (1.f - pan));
        uniPanR[u] = std::sqrt(0.5f * (1.f + pan));
    }

    for (auto& v : m_voices) {
        if (!v.active) continue;
        // Pitches and filter are refreshed every 16 samples, when they move: inaudible, and most of the cost of a unison voice
        double dt1[MAX_UNI] = {}, dt2[MAX_UNI] = {}, dtSub = 0;
        float lastKey = NAN, lastEnv = NAN;
        for (int i = 0; i < n; ++i) {
            v.curKey = v.targetKey + (v.curKey - v.targetKey) * glideCoef;
            if ((i & 15) == 0) {
                const float key = v.curKey + bend();
                if (key != lastKey) {
                    lastKey = key;
                    for (int u = 0; u < uni; ++u) {
                        dt1[u] = midiToHz(key + uniDet[u] / 100.f) / m_sr;
                        if (mix2 > 0.f) dt2[u] = midiToHz(key + p[Osc2Semi] + uniDet[u] / 100.f * 0.7f + det / 200.f) / m_sr;
                    }
                    dtSub = midiToHz(key - 12) / m_sr;
                }
                if (const float fe = v.fenv.value; fe != lastEnv) {
                    lastEnv = fe;
                    float cut = p[Cutoff] * std::pow(2.f, p[FilterEnv] * fe * 6.f) * (0.6f + 0.4f * v.vel);
                    v.filt[0].set(m_sr, cut, p[Resonance]);
                    v.filt[1].set(m_sr, cut, p[Resonance]);
                }
            }
            v.fenv.next();
            float amp = v.amp.next();
            if (!v.amp.active()) { v.active = false; break; }
            float l = 0, r = 0;
            for (int u = 0; u < uni; ++u) {
                float s = v.osc1[u].next(w1, dt1[u], v.tri1[u]) * (1.f - mix2 * 0.5f);
                if (mix2 > 0.f) s += v.osc2[u].next(w2, dt2[u], v.tri2[u]) * mix2;
                l += s * uniPanL[u];
                r += s * uniPanR[u];
            }
            l *= uniNorm; r *= uniNorm;
            if (subAmt > 0) {
                float s = v.sub.next(3, dtSub, v.subTri) * subAmt;
                l += s; r += s;
            }
            if (noiseAmt > 0) { float s = m_rng.next() * noiseAmt * 0.5f; l += s; r += s; }
            float g = amp * v.vel * 0.35f;
            L[i] += v.filt[0].process(l) * g * v.left;
            R[i] += v.filt[1].process(r) * g * v.right;
        }
    }
}


} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar Synth", "Instrument|Synth", { 0x109D10FE, 0x082741AF, 0xB7614518, 0xFBBA8BAF }, true, false, "",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::params::synth(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::plugins::SynthInstrument()); } } })
