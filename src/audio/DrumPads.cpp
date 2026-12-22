#include "DrumPads.h"

#include <cmath>

namespace halfstar {

bool DrumPadsInstrument::isSilent() const {
    for (const Voice& v : m_voices) if (v.active) return false;
    return true;
}

void DrumPadsInstrument::begin(const Track& ch) {
    m_done = 0;
    m_p = ch.params.size() >= size_t(pads::COUNT * PadP::Count) ? ch.params.data() : nullptr;
    for (int i = 0; i < pads::COUNT; ++i) m_silent[size_t(i)] = pads::silent(ch, i);
    for (Voice& v : m_voices) if (v.active && m_silent[size_t(v.pad)]) v.choked = true;
}

// The song always begins with the same sounds, and an export is what was heard
void DrumPadsInstrument::allNotesOff() {
    for (Voice& v : m_voices) v.active = false;
    m_last.fill(-1);
    m_chance = SEED;
}

void DrumPadsInstrument::noteOn(const NoteEvent& e, const Track& ch) {
    const int pad = pads::padOf(e.key);
    if (pad < 0 || !m_p || m_silent[size_t(pad)]) return;
    std::array<const SamplePtr*, pads::MOST> there;
    int count = 0;
    for (const SamplePtr& s : m_sounds[size_t(pad)]) if (s && s->frames() >= 2) there[size_t(count++)] = &s;
    if (!count) return;
    const float* p = m_p + pads::param(pad, 0);
    if (const int group = int(p[PadP::Choke]); group > 0)
        for (Voice& v : m_voices) if (v.active && int(m_p[pads::param(v.pad, PadP::Choke)]) == group) v.choked = true;

    const int pick = pads::pick(ch, pad);
    if (pick == PadMore::Together) {
        for (int i = 0; i < count; ++i) strike(pad, *there[size_t(i)], e);
        return;
    }
    int& last = m_last[size_t(pad)];
    int which = 0;
    if (pick == PadMore::ByStrength) which = std::clamp(int(e.velocity * float(count)), 0, count - 1);
    else if (pick == PadMore::ByChance && count > 1) {      // never twice the same in a row
        m_chance ^= m_chance << 13; m_chance ^= m_chance >> 17; m_chance ^= m_chance << 5;
        which = last < 0 || last >= count ? int(m_chance % unsigned(count)) : (last + 1 + int(m_chance % unsigned(count - 1))) % count;
    } else which = (last + 1) % count;
    last = which;
    strike(pad, *there[size_t(which)], e);
}

void DrumPadsInstrument::strike(int pad, const SamplePtr& sound, const NoteEvent& e) {
    const float* p = m_p + pads::param(pad, 0);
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
    v.sound = sound;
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
