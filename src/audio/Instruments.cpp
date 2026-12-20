#include "Instruments.h"

#include <cmath>

namespace halfstar {

using namespace dsp;

void Instrument::process(float* L, float* R, int n, const std::vector<NoteEvent>& events, const Channel& ch) {
    begin(ch);
    int pos = 0;
    for (const auto& e : events) {
        int off = std::clamp(e.offset, 0, n);
        if (off > pos) { render(L + pos, R + pos, off - pos); pos = off; }
        if (e.on) noteOn(e, ch); else noteOff(e);
    }
    if (pos < n) render(L + pos, R + pos, n - pos);
}

std::unique_ptr<Instrument> createInstrument(InstrumentType t) {
    switch (t) {
    case InstrumentType::Sampler: return std::make_unique<SamplerInstrument>();
    case InstrumentType::Bass808: return std::make_unique<Bass808Instrument>();
    case InstrumentType::Synth: return std::make_unique<SynthInstrument>();
    default: return nullptr;
    }
}

// ===========================================================================
// Sampler
// ===========================================================================
void SamplerInstrument::begin(const Channel& ch) {
    if (m_pending) { m_sample = std::move(m_pending); m_pending.reset(); }
    m_p = ch.params.data();
    m_slices = ch.slicePoints;
    m_oneShot = m_p[SamplerP::OneShot] >= 0.5f;
}

void SamplerInstrument::allNotesOff() {
    for (auto& v : m_voices) v.active = false;
}

bool SamplerInstrument::isSilent() const {
    for (auto& v : m_voices) if (v.active) return false;
    return true;
}

void SamplerInstrument::noteOn(const NoteEvent& e, const Channel&) {
    using namespace SamplerP;
    if (!m_sample || m_sample->frames() < 2) return;
    const float* p = m_p;
    const int frames = m_sample->frames();
    const int root = int(p[RootKey]);
    const bool slicing = p[Slices] >= 0.5f && m_slices.size() > 1;

    double start = 0, end = frames;
    float semis = p[Pitch] + p[Fine] / 100.f;
    if (slicing) {
        int idx = e.key - root;
        if (idx < 0 || idx >= int(m_slices.size())) return;
        start = m_slices[size_t(idx)] * frames;
        end = (idx + 1 < int(m_slices.size()) ? m_slices[size_t(idx) + 1] : 1.f) * frames;
    } else {
        semis += float(e.key - root);
        start = p[Start] * frames;
    }
    if (end - start < 2) return;

    if (p[CutItself] >= 0.5f || slicing)
        for (auto& v : m_voices) if (v.active) v.fadingOut = true;

    Voice* voice = nullptr;
    for (auto& v : m_voices) if (!v.active) { voice = &v; break; }
    if (!voice) { // vol de voix : la plus avancée
        voice = &m_voices[0];
        for (auto& v : m_voices) if (v.env.value < voice->env.value) voice = &v;
    }
    Voice& v = *voice;
    v.active = true;
    v.tag = e.voiceTag;
    v.sample = m_sample;
    v.reverse = p[Reverse] >= 0.5f;
    v.inc = std::pow(2.0, semis / 12.0) * (m_sample->sampleRate / m_sr);
    v.startPos = start;
    v.end = end;
    v.pos = v.reverse ? end - 1 : start;
    v.gain = e.velocity;
    v.fade = 1.f;
    v.fadingOut = false;
    v.env.setup(m_sr, p[Attack], p[Decay], p[Sustain], p[Release]);
    v.env.value = 0;
    v.env.gate(true);
    for (auto& f : v.filt) { f.reset(); f.set(m_sr, p[Cutoff], p[Resonance]); }
}

void SamplerInstrument::noteOff(const NoteEvent& e) {
    if (m_oneShot) return;
    for (auto& v : m_voices) if (v.active && v.tag == e.voiceTag) v.env.gate(false);
}

void SamplerInstrument::render(float* L, float* R, int n) {
    using namespace SamplerP;
    if (!m_p) return;
    const bool useFilter = m_p[Cutoff] < 19900.f;
    const float fadeStep = 1.f / (0.004f * m_sr);
    for (auto& v : m_voices) {
        if (!v.active) continue;
        const Sample& s = *v.sample;
        const float* sl = s.left.data();
        const float* sr = s.right.data();
        if (useFilter) for (auto& f : v.filt) f.set(m_sr, m_p[Cutoff], m_p[Resonance]);
        for (int i = 0; i < n; ++i) {
            if (v.reverse ? v.pos < v.startPos : v.pos >= v.end - 1) { v.active = false; break; }
            int i0 = int(v.pos);
            float fr = float(v.pos - i0);
            int i1 = std::min(i0 + 1, int(s.left.size()) - 1);
            float l = sl[i0] + (sl[i1] - sl[i0]) * fr;
            float r = sr[i0] + (sr[i1] - sr[i0]) * fr;
            float env = v.env.next();
            if (!v.env.active()) { v.active = false; break; }
            if (v.fadingOut) {
                v.fade -= fadeStep;
                if (v.fade <= 0) { v.active = false; break; }
            }
            float g = env * v.gain * v.fade;
            if (useFilter) { l = v.filt[0].process(l); r = v.filt[1].process(r); }
            L[i] += l * g;
            R[i] += r * g;
            v.pos += v.reverse ? -v.inc : v.inc;
        }
        if (!v.active) v.sample.reset();
    }
}

// ===========================================================================
// 808 : sinus avec enveloppe de hauteur (punch), glide, saturation
// ===========================================================================
void Bass808Instrument::noteOn(const NoteEvent& e, const Channel&) {
    using namespace B808P;
    const float* p = m_p;
    const int mode = int(p[GlideMode]);
    const bool sounding = m_env.active() && m_env.stage != Adsr::Release;
    const bool glide = sounding && ((mode == 0 && e.slide) || (mode == 1 && !m_held.empty()));
    m_held.push_back({ e.voiceTag, e.key });
    if (glide) {
        m_glideFrom = m_curKey;
        m_targetKey = float(e.key);
        m_glidePos = 0;
        m_glideInc = 1.f / std::max(1.f, p[Glide] * m_sr);
        return;
    }
    m_curKey = m_targetKey = m_glideFrom = float(e.key);
    m_glidePos = 1;
    m_punchT = 0;
    m_clickT = 0;
    m_phase = 0;
    m_vel = e.velocity;
    m_env.setup(m_sr, 0.0015f, p[Decay], p[Sustain], p[Release]);
    if (!m_env.active()) m_env.value = 0;
    m_env.gate(true);
    m_lp.reset();
}

void Bass808Instrument::noteOff(const NoteEvent& e) {
    m_held.erase(std::remove_if(m_held.begin(), m_held.end(), [&](auto& h) { return h.first == e.voiceTag; }), m_held.end());
    if (m_held.empty()) { m_env.gate(false); return; }
    // Legato : on revient sur la dernière note encore tenue
    float back = float(m_held.back().second);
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
    for (int i = 0; i < n; ++i) {
        if (m_glidePos < 1.f) {
            m_glidePos = std::min(1.f, m_glidePos + m_glideInc);
            float t = m_glidePos * m_glidePos * (3 - 2 * m_glidePos); // courbe douce
            m_curKey = m_glideFrom + (m_targetKey - m_glideFrom) * t;
        }
        float punch = 0;
        if (m_punchT < 1.f) {
            m_punchT += punchRate;
            float k = 1.f - std::min(1.f, m_punchT);
            punch = p[Punch] * k * k;
        }
        float hz = midiToHz(m_curKey + p[Tune] + punch);
        m_phase += hz / m_sr;
        if (m_phase >= 1.0) m_phase -= 1.0;
        float ph = float(m_phase) * TWO_PI;
        float x = std::sin(ph) + tone * (0.35f * std::sin(2 * ph) + 0.2f * std::sin(3 * ph));
        x = std::tanh(x * drive) * norm;
        if (m_clickT < clickLen) {
            float k = 1.f - m_clickT / clickLen;
            x += p[Click] * k * k * (0.6f * m_rng.next() + 0.8f * std::sin(ph * 6.f));
            m_clickT += 1;
        }
        float env = m_env.next();
        x = m_lp.process(x) * env * m_vel * 0.8f;
        L[i] += x;
        R[i] += x;
        if (!m_env.active()) break;
    }
}

// ===========================================================================
// Synthé soustractif : 2 oscillateurs, unisson, sub, bruit, filtre + enveloppes
// ===========================================================================
void SynthInstrument::begin(const Channel& ch) { m_p = ch.params.data(); }

void SynthInstrument::allNotesOff() {
    for (auto& v : m_voices) v.active = false;
    m_monoHeld.clear();
}

bool SynthInstrument::isSilent() const {
    for (auto& v : m_voices) if (v.active) return false;
    return true;
}

void SynthInstrument::setupEnvs(Voice& v) {
    using namespace SynthP;
    v.amp.setup(m_sr, m_p[Attack], m_p[Decay], m_p[Sustain], m_p[Release]);
    v.fenv.setup(m_sr, m_p[FAttack], m_p[FDecay], m_p[FSustain], m_p[FRelease]);
}

void SynthInstrument::noteOn(const NoteEvent& e, const Channel&) {
    using namespace SynthP;
    const bool mono = m_p[Mono] >= 0.5f;
    if (mono) {
        Voice& v = m_voices[0];
        bool legato = v.active && v.amp.stage != Adsr::Release && !m_monoHeld.empty();
        m_monoHeld.push_back({ e.voiceTag, e.key });
        v.tag = e.voiceTag;
        v.key = e.key;
        v.targetKey = float(e.key);
        if (!legato || !(m_p[Glide] > 0.002f || e.slide)) v.curKey = float(e.key);
        if (!legato) {
            v.vel = e.velocity;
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
    v.curKey = v.targetKey = float(e.key);
    v.vel = e.velocity;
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

void SynthInstrument::noteOff(const NoteEvent& e) {
    using namespace SynthP;
    if (m_p && m_p[Mono] >= 0.5f) {
        m_monoHeld.erase(std::remove_if(m_monoHeld.begin(), m_monoHeld.end(), [&](auto& h) { return h.first == e.voiceTag; }),
                         m_monoHeld.end());
        Voice& v = m_voices[0];
        if (m_monoHeld.empty()) { v.amp.gate(false); v.fenv.gate(false); }
        else { v.targetKey = float(m_monoHeld.back().second); v.key = m_monoHeld.back().second; }
        return;
    }
    for (auto& v : m_voices)
        if (v.active && v.tag == e.voiceTag) { v.amp.gate(false); v.fenv.gate(false); }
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
        for (int i = 0; i < n; ++i) {
            v.curKey = v.targetKey + (v.curKey - v.targetKey) * glideCoef;
            if ((i & 15) == 0) {
                float fe = v.fenv.value;
                float cut = p[Cutoff] * std::pow(2.f, p[FilterEnv] * fe * 6.f) * (0.6f + 0.4f * v.vel);
                v.filt[0].set(m_sr, cut, p[Resonance]);
                v.filt[1].set(m_sr, cut, p[Resonance]);
            }
            v.fenv.next();
            float amp = v.amp.next();
            if (!v.amp.active()) { v.active = false; break; }
            float l = 0, r = 0;
            for (int u = 0; u < uni; ++u) {
                double dt1 = midiToHz(v.curKey + uniDet[u] / 100.f) / m_sr;
                double dt2 = midiToHz(v.curKey + p[Osc2Semi] + uniDet[u] / 100.f * 0.7f + det / 200.f) / m_sr;
                float s = v.osc1[u].next(w1, dt1, v.tri1[u]) * (1.f - mix2 * 0.5f)
                        + v.osc2[u].next(w2, dt2, v.tri2[u]) * mix2;
                l += s * uniPanL[u];
                r += s * uniPanR[u];
            }
            l *= uniNorm; r *= uniNorm;
            if (subAmt > 0) {
                float s = v.sub.next(3, midiToHz(v.curKey - 12) / m_sr, v.subTri) * subAmt;
                l += s; r += s;
            }
            if (noiseAmt > 0) { float s = m_rng.next() * noiseAmt * 0.5f; l += s; r += s; }
            float g = amp * v.vel * 0.35f;
            L[i] += v.filt[0].process(l) * g;
            R[i] += v.filt[1].process(r) * g;
        }
    }
}

} // namespace halfstar
