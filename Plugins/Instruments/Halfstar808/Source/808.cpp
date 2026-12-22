// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar 808 — VST3 instrument built with the Halfstar Plugin Kit.
#include "808Params.h"
#include "halfstar/kit/Dsp.h"
#include "halfstar/kit/Vst3Plugin.h"

#include <array>
#include <utility>

namespace halfstar::plugins {

using namespace halfstar::dsp;

class Bass808Instrument : public kit::InstrumentProcessor {
public:
    void reset() override;
protected:
    void noteOn(const kit::NoteEvent& e) override;
    void noteOff(const kit::NoteEvent& e) override;
    void render(float* L, float* R, int n) override;
private:
    dsp::Adsr m_env;
    double m_phase = 0;
    float m_curKey = 36, m_targetKey = 36, m_glideFrom = 36;
    float m_glidePos = 1, m_glideInc = 1;
    float m_punchT = 1, m_vel = 1, m_clickT = 1;
    dsp::Svf m_lp;
    dsp::Rng m_rng;
    std::vector<std::pair<int, float>> m_held; // (tag, key)
    float m_left = 1, m_right = 1;
};

void Bass808Instrument::reset() { m_env.kill(); m_held.clear(); m_rng = {}; }

void Bass808Instrument::noteOn(const kit::NoteEvent& e) {
    using namespace B808P;
    const float* p = m_p;
    const int mode = int(p[GlideMode]);
    const bool sounding = m_env.active() && m_env.stage != Adsr::Release;
    const bool glide = sounding && ((mode == 0 && e.slide) || (mode == 1 && !m_held.empty()));
    m_held.push_back({ e.voiceTag, e.pitch() });
    if (glide) {
        m_glideFrom = m_curKey;
        m_targetKey = e.pitch();
        m_glidePos = 0;
        m_glideInc = 1.f / std::max(1.f, p[Glide] * m_sr);
        return;
    }
    m_curKey = m_targetKey = m_glideFrom = e.pitch();
    m_glidePos = 1;
    m_punchT = 0;
    m_clickT = 0;
    m_phase = 0;
    m_vel = e.velocity;
    panGains(e.pan, m_left, m_right);
    m_env.setup(m_sr, 0.0015f, p[Decay], p[Sustain], p[Release]);
    if (!m_env.active()) m_env.value = 0;
    m_env.gate(true);
    m_lp.reset();
}

void Bass808Instrument::noteOff(const kit::NoteEvent& e) {
    m_held.erase(std::remove_if(m_held.begin(), m_held.end(), [&](auto& h) { return h.first == e.voiceTag; }), m_held.end());
    if (m_held.empty()) { m_env.gate(false); return; }
    // Legato: return to the last note still held
    float back = m_held.back().second;
    if (back != m_targetKey && int(m_p[B808P::GlideMode]) != 2) {
        m_glideFrom = m_curKey;
        m_targetKey = back;
        m_glidePos = 0;
        m_glideInc = 1.f / std::max(1.f, m_p[B808P::Glide] * m_sr);
    }
}

void Bass808Instrument::render(float* L, float* R, int n) {
    using namespace B808P;
    if (!m_env.active() || !m_p) return;
    const float* p = m_p;
    const float punchRate = 1.f / std::max(1.f, p[PunchTime] * m_sr);
    const float drive = 1.f + p[Drive] * 10.f;
    const float norm = 1.f / std::tanh(drive);
    const float tone = p[Tone];
    const float clickLen = 0.006f * m_sr;
    m_lp.set(m_sr, p[Cutoff], 0.1f);
    float note = NAN, hz = 0;       // the pitch, only computed when it moves
    for (int i = 0; i < n; ++i) {
        if (m_glidePos < 1.f) {
            m_glidePos = std::min(1.f, m_glidePos + m_glideInc);
            float t = m_glidePos * m_glidePos * (3 - 2 * m_glidePos); // smooth curve
            m_curKey = m_glideFrom + (m_targetKey - m_glideFrom) * t;
        }
        float punch = 0;
        if (m_punchT < 1.f) {
            m_punchT += punchRate;
            float k = 1.f - std::min(1.f, m_punchT);
            punch = p[Punch] * k * k;
        }
        if (const float now = m_curKey + p[Tune] + punch + bend(); now != note) hz = midiToHz(note = now);
        m_phase += hz / m_sr;
        if (m_phase >= 1.0) m_phase -= 1.0;
        const float ph = float(m_phase);
        float x = fastSine(ph);
        if (tone > 0) x += tone * (0.35f * fastSine(2 * ph) + 0.2f * fastSine(3 * ph));
        x = std::tanh(x * drive) * norm;
        if (m_clickT < clickLen) {
            float k = 1.f - m_clickT / clickLen;
            x += p[Click] * k * k * (0.6f * m_rng.next() + 0.8f * std::sin(ph * TWO_PI * 6.f));
            m_clickT += 1;
        }
        float env = m_env.next();
        x = m_lp.process(x) * env * m_vel * 0.8f;
        L[i] += x * m_left;
        R[i] += x * m_right;
        if (!m_env.active()) break;
    }
}


} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar 808", "Instrument|Drum|Synth", { 0xD54BCE24, 0xDB3B48A0, 0xBAC443B0, 0x25398969 }, true, false, "",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::params::bass808(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::plugins::Bass808Instrument()); } } })
