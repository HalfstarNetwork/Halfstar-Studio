#include "DrumPads.h"

#include <cmath>

namespace halfstar {

bool DrumPadsInstrument::isSilent() const {
    for (const Voice& v : m_voices) if (v.active) return false;
    return true;
}

void DrumPadsInstrument::noteOn(const NoteEvent& e, const Track&) {
    const int pad = pads::padOf(e.key);
    if (pad < 0 || !m_p || !m_sounds[size_t(pad)] || m_sounds[size_t(pad)]->frames() < 2) return;
    const float* p = m_p + pads::param(pad, 0);
    if (const int group = int(p[PadP::Choke]); group > 0)
        for (Voice& v : m_voices) if (v.active && int(m_p[pads::param(v.pad, PadP::Choke)]) == group) v.choked = true;

    // A free voice, otherwise the oldest one
    Voice* voice = &m_voices[0];
    for (Voice& v : m_voices) {
        if (!v.active) { voice = &v; break; }
        if (v.age < voice->age) voice = &v;
    }
    Voice& v = *voice;
    v.active = true;
    v.choked = false;
    v.pad = pad;
    v.age = ++m_age;
    v.sound = m_sounds[size_t(pad)];
    const double frames = v.sound->frames(), start = std::min(double(p[PadP::Start]) * frames, frames - 2);
    const bool back = p[PadP::Reverse] >= 0.5f;
    v.step = (back ? -1 : 1) * std::pow(2.0, (p[PadP::Pitch] + e.tune) / 12.0) * v.sound->sampleRate / m_sr;
    v.pos = back ? frames - 1 - start : start;
    v.velocity = e.velocity;
    dsp::panGains(e.pan, v.left, v.right);
    v.env = v.fade = 1;
    // At the end of its travel the knob lets the sound ring whole
    v.fall = p[PadP::Decay] >= 9.9f ? 1.f : std::exp(-4.6f / (p[PadP::Decay] * m_sr));
    for (auto& f : v.filter) f.reset();
}

void DrumPadsInstrument::render(float* L, float* R, int n) {
    const int from = m_done;
    m_done += n;
    if (!m_p) return;
    const float fadeStep = 1.f / (0.004f * m_sr);
    for (Voice& v : m_voices) {
        if (!v.active) continue;
        const float* p = m_p + pads::param(v.pad, 0);
        const Sample& s = *v.sound;
        const int last = s.frames() - 1;
        const Place& own = m_places[size_t(v.pad)];
        float* outL = own.l ? own.l + from : L;
        float* outR = own.r ? own.r + from : R;
        float gl, gr;
        dsp::panGains(p[PadP::Pan], gl, gr);
        gl *= v.left;
        gr *= v.right;
        const float level = dsp::faderGain(p[PadP::Level]) * v.velocity;
        const bool filtered = p[PadP::Cutoff] < 19900.f;
        if (filtered) for (auto& f : v.filter) f.set(m_sr, p[PadP::Cutoff], 0.f);
        for (int i = 0; i < n; ++i) {
            if (v.pos < 0 || v.pos > last || v.env < 1e-4f) { v.active = false; break; }
            const int i0 = int(v.pos), before = std::max(i0 - 1, 0), i1 = std::min(i0 + 1, last), i2 = std::min(i0 + 2, last);
            const float t = float(v.pos - i0);
            // Hermite curve: a transposed drum keeps its highs
            const auto read = [&](const std::vector<float>& x) {
                const float a = x[size_t(before)], b = x[size_t(i0)], c = x[size_t(i1)], d = x[size_t(i2)];
                return ((0.5f * (d - a) + 1.5f * (b - c)) * t + a - 2.5f * b + 2.f * c - 0.5f * d) * t * t + 0.5f * (c - a) * t + b;
            };
            float l = read(s.left), r = read(s.right);
            if (filtered) { l = v.filter[0].process(l); r = v.filter[1].process(r); }
            if (v.choked && (v.fade -= fadeStep) <= 0) { v.active = false; break; }
            const float g = level * v.env * v.fade;
            outL[i] += l * g * gl;
            outR[i] += r * g * gr;
            v.env *= v.fall;
            v.pos += v.step * m_bend;
        }
        if (!v.active) v.sound.reset();
    }
}

} // namespace halfstar
