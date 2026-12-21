#include "Instruments.h"

#include <cmath>

namespace halfstar {

using namespace dsp;

void Instrument::process(float* L, float* R, int n, const std::vector<NoteEvent>& events, const Track& ch) {
    begin(ch);
    int pos = 0;
    for (const auto& e : events) {
        int off = std::clamp(e.offset, 0, n);
        if (off > pos) { render(L + pos, R + pos, off - pos); pos = off; }
        if (e.on) noteOn(e, ch); else noteOff(e);
    }
    if (pos < n) render(L + pos, R + pos, n - pos);
}

// Only the sampler is part of the core: the other instruments are native VST3
// plugins (Plugins/Instruments) loaded by the engine.
std::unique_ptr<Instrument> createInstrument(InstrumentType t) {
    switch (t) {
    case InstrumentType::Sampler: return std::make_unique<SamplerInstrument>();
    default: return nullptr;
    }
}

// ===========================================================================
// Sampler
// ===========================================================================
void SamplerInstrument::begin(const Track& ch) {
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

void SamplerInstrument::noteOn(const NoteEvent& e, const Track&) {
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
    if (!voice) { // voice stealing: quietest voice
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
            // A curve through the four samples around the position (Hermite): transposed sounds
            // keep their highs, which a straight line between two samples dulls
            const int last = s.frames() - 1, im = std::max(i0 - 1, 0), i1 = std::min(i0 + 1, last), i2 = std::min(i0 + 2, last);
            const auto read = [&](const float* x) {
                const float c1 = 0.5f * (x[i1] - x[im]), c2 = x[im] - 2.5f * x[i0] + 2.f * x[i1] - 0.5f * x[i2], c3 = 0.5f * (x[i2] - x[im]) + 1.5f * (x[i0] - x[i1]);
                return ((c3 * fr + c2) * fr + c1) * fr + x[i0];
            };
            float l = read(sl), r = read(sr);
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

} // namespace halfstar
