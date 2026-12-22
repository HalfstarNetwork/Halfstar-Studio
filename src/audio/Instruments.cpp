#include "Instruments.h"
#include "DrumPads.h"
#include "SoundBankInstrument.h"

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
    case InstrumentType::DrumPads: return std::make_unique<DrumPadsInstrument>();
    case InstrumentType::SoundFont: return std::make_unique<SoundBankInstrument>();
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
    float semis = p[Pitch] + p[Fine] / 100.f + e.tune;
    if (slicing) {
        int idx = e.key - root;
        if (idx < 0 || idx >= int(m_slices.size())) return;
        start = m_slices[size_t(idx)] * frames;
        end = (idx + 1 < int(m_slices.size()) ? m_slices[size_t(idx) + 1] : 1.f) * frames;
    } else {
        semis += float(e.key - root);
        end = std::max(2.0, double(p[End]) * frames);
        start = std::min(double(p[Start]) * frames, end - 2);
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
    v.dir = p[Reverse] >= 0.5f ? -1 : 1;
    v.inc = std::pow(2.0, semis / 12.0) * (m_sample->sampleRate / m_sr);
    v.startPos = start;
    v.end = end;
    v.pos = v.dir < 0 ? end - 1 : start;
    v.softEdge = v.dir < 0 ? start > 0 : end < frames;
    v.loop = slicing ? 0 : int(p[Loop]);
    v.loopStart = std::min(double(p[LoopStart]) * frames, end);
    if (end - v.loopStart < 32) v.loop = 0;
    // The crossfade plays what is on the other side of the loop: no longer than what is there
    v.crossfade = v.loop != 1 ? 0 : std::min({ double(p[Crossfade]) * m_sample->sampleRate, end - v.loopStart, v.dir < 0 ? frames - end : v.loopStart });
    v.gain = e.velocity;
    panGains(e.pan, v.left, v.right);
    v.fade = 1.f;
    v.fadingOut = false;
    v.env.setup(m_sr, p[Attack], p[Decay], p[Sustain], p[Release]);
    v.env.value = 0;
    v.env.gate(true);
    for (auto& f : v.filt) { f.reset(); f.set(m_sr, p[Cutoff], p[Resonance]); }
}

void SamplerInstrument::noteOff(const NoteEvent& e) {
    // A looped sound has no end of its own: the note always stops it
    for (auto& v : m_voices) if (v.active && v.tag == e.voiceTag && (v.loop || !m_oneShot)) v.env.gate(false);
}

bool SamplerInstrument::advance(Voice& v, double bend) {
    v.pos += v.dir * v.inc * bend;
    if (v.loop) {
        const double length = v.end - v.loopStart;
        if (v.dir > 0 && v.pos >= v.end) {
            const double past = std::fmod(v.pos - v.end, length);
            if (v.loop == 1) v.pos = v.loopStart + past;
            else { v.pos = v.end - past; v.dir = -1; }
        } else if (v.dir < 0 && v.pos < v.loopStart) {
            const double past = std::fmod(v.loopStart - v.pos, length);
            if (v.loop == 1) v.pos = v.end - past;
            else { v.pos = v.loopStart + past; v.dir = 1; }
        }
        return true;
    }
    return v.dir < 0 ? v.pos >= v.startPos : v.pos < v.end - 1;
}

void SamplerInstrument::render(float* L, float* R, int n) {
    using namespace SamplerP;
    if (!m_p) return;
    const bool useFilter = m_p[Cutoff] < 19900.f;
    const float fadeStep = 1.f / (0.004f * m_sr);
    const double edge = 0.002 * m_sr;
    for (auto& v : m_voices) {
        if (!v.active) continue;
        const Sample& s = *v.sample;
        const int last = s.frames() - 1;
        // A curve through the four samples around the position (Hermite): transposed sounds keep
        // their highs, which a straight line between two samples dulls
        auto read = [&](double pos, float& l, float& r) {
            const int i0 = std::clamp(int(pos), 0, last), im = std::max(i0 - 1, 0), i1 = std::min(i0 + 1, last), i2 = std::min(i0 + 2, last);
            const float fr = float(pos - i0);
            const auto side = [&](const std::vector<float>& x) {
                const float a = x[size_t(im)], b = x[size_t(i0)], c = x[size_t(i1)], d = x[size_t(i2)];
                return ((0.5f * (d - a) + 1.5f * (b - c)) * fr + a - 2.5f * b + 2.f * c - 0.5f * d) * fr * fr + 0.5f * (c - a) * fr + b;
            };
            l = side(s.left);
            r = side(s.right);
        };
        if (useFilter) for (auto& f : v.filt) f.set(m_sr, m_p[Cutoff], m_p[Resonance]);
        for (int i = 0; i < n; ++i) {
            float l, r;
            read(v.pos, l, r);
            if (v.crossfade > 1) {
                const double left = v.dir > 0 ? v.end - v.pos : v.pos - v.loopStart;   // before the jump
                if (left < v.crossfade) {
                    float l2, r2;
                    read(v.pos - v.dir * (v.end - v.loopStart), l2, r2);
                    const float t = 1.f - float(left / v.crossfade);
                    l += (l2 - l) * t;
                    r += (r2 - r) * t;
                }
            }
            float env = v.env.next();
            if (!v.env.active()) { v.active = false; break; }
            if (v.fadingOut) {
                v.fade -= fadeStep;
                if (v.fade <= 0) { v.active = false; break; }
            }
            float g = env * v.gain * v.fade;
            if (v.softEdge && !v.loop) {
                const double left = (v.dir > 0 ? v.end - v.pos : v.pos - v.startPos) / v.inc;
                if (left < edge) g *= float(std::max(0.0, left / edge));
            }
            if (useFilter) { l = v.filt[0].process(l); r = v.filt[1].process(r); }
            L[i] += l * g * v.left;
            R[i] += r * g * v.right;
            if (!advance(v, m_bend)) { v.active = false; break; }
        }
        if (!v.active) v.sample.reset();
    }
}

} // namespace halfstar
