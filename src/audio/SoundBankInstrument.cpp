#include "SoundBankInstrument.h"

#include <algorithm>
#include <cmath>

namespace halfstar {

using namespace dsp;
using soundbank::LoopMode;
using soundbank::Zone;

void SoundBankInstrument::Shape::start(const soundbank::Envelope& e, float sr, bool isVolume, float holdScale, float decayScale) {
    *this = {};
    exponential = isVolume;
    wait = int(e.delay * sr);
    hold = int(std::min(100.f, e.hold * holdScale) * sr);
    sustain = std::clamp(e.sustain, 0.f, 1.f);
    attack = 1.f / std::max(1.f, e.attack * sr);
    // From the top to nothing: -100 dB for the volume. Never at once, it would click
    const auto fall = [&](float seconds) { const float samples = std::max(0.004f, seconds) * sr; return isVolume ? std::pow(10.f, -5.f / samples) : 1.f / samples; };
    decay = fall(e.decay * decayScale);
    release = fall(e.release);
}

float SoundBankInstrument::Shape::next() {
    switch (stage) {
    case Delay: if (wait-- > 0) return 0; stage = Attack; [[fallthrough]];
    case Attack:
        value += attack;
        if (value >= 1.f) { value = 1.f; stage = Hold; }
        break;
    case Hold: if (hold-- <= 0) stage = Decay; break;
    case Decay:
        value = exponential ? value * decay : value - decay;
        if (value <= std::max(sustain, 1e-5f)) { value = sustain; stage = exponential && sustain < 1e-5f ? Over : Sustain; }
        break;
    case Sustain: break;
    case Release:
        value = exponential ? value * release : value - release;
        if (value < 1e-5f) { value = 0; stage = Over; }
        break;
    case Over: return 0;
    }
    return value;
}

soundbank::PresetPtr SoundBankInstrument::setPreset(soundbank::PresetPtr p) {
    allNotesOff();
    m_preset.swap(p);
    m_turns.assign(m_preset ? m_preset->zones.size() : 0, 0);
    return p;
}

void SoundBankInstrument::allNotesOff() {
    for (Voice& v : m_voices) v.active = false;
    // The song plays the same way each time it starts
    std::fill(m_turns.begin(), m_turns.end(), 0);
    m_chance = {};
}

bool SoundBankInstrument::isSilent() const {
    return std::none_of(m_voices.begin(), m_voices.end(), [](const Voice& v) { return v.active; });
}

void SoundBankInstrument::begin(const Track& ch) { m_p = ch.params.size() >= size_t(BankP::Count) ? ch.params.data() : nullptr; }

void SoundBankInstrument::noteOn(const NoteEvent& e, const Track&) {
    if (!m_preset || !m_p) return;
    const int key = e.key + int(m_p[BankP::Transpose]);
    const int velocity = std::clamp(int(std::lround(e.velocity * 127.f)), 1, 127);
    const float chance = (m_chance.next() + 1.f) * 0.5f;
    const float volume = 0.5f * dbToGain(m_p[BankP::Gain]);
    ++m_note;
    if (m_p[BankP::Mono] >= 0.5f) for (Voice& v : m_voices) if (v.active) v.choked = true;

    for (size_t i = 0; i < m_preset->zones.size(); ++i) {
        const Zone& z = m_preset->zones[i];
        if (key < z.lowKey || key > z.highKey || velocity < z.lowVelocity || velocity > z.highVelocity) continue;
        if (chance < z.lowChance || (chance >= z.highChance && z.highChance < 1.f)) continue;
        if (z.turns > 1 && m_turns[i]++ % z.turns != z.turn - 1) continue;

        // An open hi-hat stops when the closed one is hit
        if (z.group) for (Voice& v : m_voices) if (v.active && v.note != m_note && v.zone->cutBy == z.group) v.choked = true;

        Voice* free = nullptr;
        for (Voice& v : m_voices) if (!v.active) { free = &v; break; }
        if (!free) {    // the quietest one leaves its place, among those that are let go if there are some
            const auto heard = [](const Voice& v) { return v.volume.value * std::max(v.gainL, v.gainR) * v.fade + (v.released ? 0.f : 10.f); };
            free = &*std::min_element(m_voices.begin(), m_voices.end(), [&](const Voice& a, const Voice& b) { return heard(a) < heard(b); });
        }
        Voice& v = *free;
        v = {};
        v.active = true;
        v.tag = e.voiceTag;
        v.note = m_note;
        v.zone = &z;
        v.pos = z.start;
        // Ten octaves at most: some files hold anything
        const float cents = std::clamp(float(key - z.root) * z.keyTrack + z.tune + m_p[BankP::Fine] + e.tune * 100.f, -12000.f, 12000.f);
        v.step = std::pow(2.0, double(cents) / 1200.0) * z.wave->rate / m_sr;
        const float strength = float(velocity) / 127.f, track = z.velocityTrack * m_p[BankP::Velocity];
        const float gain = volume * z.gain * (1.f - track + track * strength * strength);
        float l, r;
        panGains(std::clamp(z.pan * m_p[BankP::Width], -1.f, 1.f), l, r);
        float left, right;
        panGains(e.pan, left, right);
        v.gainL = gain * l * left;
        v.gainR = gain * r * right;
        // High notes die sooner than low ones
        const float octaves = float(60 - key);
        soundbank::Envelope shape = z.volume;
        shape.attack = std::max(shape.attack, m_p[BankP::Attack]);
        shape.release = std::min(100.f, shape.release * m_p[BankP::Release]);
        v.volume.start(shape, m_sr, true, std::exp2(z.holdPerKey * octaves), std::exp2(z.decayPerKey * octaves));
        v.modulation.start(z.modulation, m_sr / CONTROL, false, 1.f, 1.f);
        // The resonance is written as the height of its peak
        v.resonance = z.resonance > 0 ? float(std::clamp(Svf::resonanceFor(z.resonance), 0.3, 0.98)) : 0.3f;
        v.cutoff = z.cutoff;
    }
}

void SoundBankInstrument::noteOff(const NoteEvent& e) {
    for (Voice& v : m_voices) {
        if (!v.active || v.released || v.tag != e.voiceTag || v.zone->oneShot) continue;
        v.released = true;
        v.volume.letGo();
        v.modulation.letGo();
    }
}

void SoundBankInstrument::renderVoice(Voice& v, float* L, float* R, int n) {
    const Zone& z = *v.zone;
    const soundbank::Wave& w = *z.wave;
    const bool stereo = !w.right.empty();
    const float fadeStep = 1.f / (0.005f * m_sr);
    const auto slow = [&](float rate, float delay, float depth) {
        const float t = float(v.age) / m_sr - delay;
        return depth == 0 || t <= 0 ? 0.f : depth * fastSine(rate * t);
    };
    for (int done = 0; done < n;) {
        const int part = std::min(n - done, CONTROL - v.age % CONTROL);
        if (v.age % CONTROL == 0) v.modulation.next();
        const float wave = slow(z.wobbleRate, z.wobbleDelay, 1.f);
        const float cents = std::clamp(slow(z.vibratoRate, z.vibratoDelay, z.vibratoDepth) + slow(5.5f, 0.2f, m_p[BankP::Vibrato] * 50.f)
                          + wave * z.wobbleToPitch + v.modulation.value * z.envelopeToPitch, -12000.f, 12000.f);
        const double step = v.step * m_bend * (cents == 0 ? 1.0 : std::exp2(double(cents) / 1200.0));
        const float tremolo = z.wobbleToVolume == 0 ? 1.f : dbToGain(wave * z.wobbleToVolume);
        float cutoff = m_p[BankP::Cutoff];
        if (v.cutoff > 0) cutoff = std::min(cutoff, v.cutoff * std::exp2((v.modulation.value * z.envelopeToCutoff + wave * z.wobbleToCutoff) / 1200.f));
        const bool filtered = cutoff < 19000.f;
        if (filtered) for (Svf& f : v.filter) f.set(m_sr, cutoff, std::max(v.resonance, 0.3f + 0.65f * m_p[BankP::Resonance]));

        const bool looping = z.loop == LoopMode::On || (z.loop == LoopMode::UntilRelease && !v.released);
        const int length = z.loopEnd - z.loopStart, last = z.end - 1;
        for (int i = done; i < done + part; ++i) {
            if (looping && v.pos >= z.loopEnd) v.pos = z.loopStart + std::fmod(v.pos - z.loopStart, double(length));
            if (!looping && v.pos >= z.end) { v.active = false; return; }
            const int i0 = int(v.pos);
            const float x = float(v.pos - i0);
            // After the end of the loop comes its beginning
            const auto at = [&](int k) { return looping && k >= z.loopEnd ? z.loopStart + (k - z.loopEnd) % length : std::clamp(k, 0, looping ? w.frames() - 1 : last); };
            const int a = at(i0 - 1), b = at(i0), c = at(i0 + 1), d = at(i0 + 2);
            const auto side = [&](const std::vector<float>& s) {
                const float p = s[size_t(a)], q = s[size_t(b)], r = s[size_t(c)], t = s[size_t(d)];
                return ((0.5f * (t - p) + 1.5f * (q - r)) * x + p - 2.5f * q + 2.f * r - 0.5f * t) * x * x + 0.5f * (r - p) * x + q;
            };
            float l = side(w.left), r = stereo ? side(w.right) : l;
            if (filtered) { l = v.filter[0].process(l); r = stereo ? v.filter[1].process(r) : l; }
            float g = v.volume.next() * tremolo;
            if (v.volume.stage == Shape::Over) { v.active = false; return; }
            if (v.choked && (v.fade -= fadeStep) <= 0) { v.active = false; return; }
            g *= v.fade;
            L[i] += l * g * v.gainL;
            R[i] += r * g * v.gainR;
            v.pos += step;
        }
        v.age += part;
        done += part;
    }
}

void SoundBankInstrument::render(float* L, float* R, int n) {
    if (!m_p) return;
    for (Voice& v : m_voices) if (v.active) renderVoice(v, L, R, n);
}

} // namespace halfstar
