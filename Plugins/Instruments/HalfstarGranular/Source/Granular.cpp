// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Granular — VST3 plugin built with the Halfstar Plugin Kit.
//
// A note is a stream of grains: very short pieces of a sound, taken around a place that can stand
// still or move along. The pitch and the speed no longer depend on each other.
#include "halfstar/kit/Dsp.h"
#include "halfstar/kit/Vst3Plugin.h"

#include <array>
#include <atomic>
#include <memory>
#include <mutex>
#include <utility>

namespace halfstar::plugins {

using namespace halfstar::dsp;

namespace GrainP { enum { Position, Speed, Spray, Size, Density, Shape, Reverse,
                          Root, Transpose, Fine, Scatter, Octaves,
                          Attack, Decay, Sustain, Release, Cutoff, Resonance, Width, Volume, Count }; }

static const kit::ParamTable& table() {
    using namespace kit;
    static const ParamTable t = {
        P("Position", 0, 1, 0.25f, Kind::Linear, "%", "Place"),
        P("Speed", -2, 2, 0, Kind::Linear, "x", "Place"),
        P("Spray", 0.001f, 2, 0.05f, Kind::Log, "s", "Place"),
        P("Grain size", 0.005f, 0.8f, 0.12f, Kind::Log, "s", "Grains"),
        P("Density", 1, 16, 6, Kind::Linear, "x", "Grains"),
        C("Shape", { "Smooth", "Plucked", "Swelling", "Hard" }, 0, "Grains"),
        P("Backwards", 0, 1, 0, Kind::Linear, "%", "Grains"),
        P("Root note", 24, 96, 60, Kind::Int, {}, "Pitch"),
        P("Transpose", -24, 24, 0, Kind::Int, "st", "Pitch"),
        P("Fine tune", -100, 100, 0, Kind::Linear, "ct", "Pitch"),
        P("Scatter", 0, 12, 0, Kind::Linear, "st", "Pitch"),
        P("Octaves", 0, 1, 0, Kind::Linear, "%", "Pitch"),
        P("Attack", 0.001f, 5, 0.05f, Kind::Log, "s", "Envelope"),
        P("Decay", 0.01f, 8, 1, Kind::Log, "s", "Envelope"),
        P("Sustain", 0, 1, 1, Kind::Linear, "%", "Envelope"),
        P("Release", 0.005f, 8, 0.6f, Kind::Log, "s", "Envelope"),
        P("Cutoff", 40, 20000, 20000, Kind::Log, "Hz", "Output"),
        P("Resonance", 0, 1, 0, Kind::Linear, "%", "Output"),
        P("Width", 0, 1, 0.6f, Kind::Linear, "%", "Output"),
        P("Volume", 0, 1, 0.7f, Kind::Linear, "%", "Output"),
    };
    return t;
}

// What the grains are taken from. The level is evened out: quiet sounds are as good as loud ones
struct Material {
    std::vector<float> side[2];
    float rate = 48000.f;
    int frames() const { return int(side[0].size()); }
    void normalize() {
        float peak = 0;
        for (const auto& s : side) for (const float v : s) peak = std::max(peak, std::abs(v));
        if (peak > 1e-5f) for (auto& s : side) for (float& v : s) v *= 0.7f / peak;
    }
};

// Heard before a sound is chosen: a choir that goes from “oo” to “ah” on a C
static std::shared_ptr<const Material> choir() {
    static const std::shared_ptr<const Material> sound = [] {
        auto m = std::make_shared<Material>();
        constexpr int seconds = 3;
        const int n = int(m->rate) * seconds;
        for (auto& s : m->side) s.assign(size_t(n), 0.f);
        Rng random;
        for (int singer = 0; singer < 5; ++singer) {
            const float detune = std::exp2(random.next() * 8.f / 1200.f), place = random.next(), wobble = 4.6f + random.next() * 0.8f;
            for (int h = 1; h <= 12; ++h) {
                const float hz = 261.626f * detune * float(h);
                float phase = random.next(), vowel = 0, vibrato = 1, left, right;
                panGains(place, left, right);
                for (int i = 0; i < n; ++i) {
                    if (i % 32 == 0) {
                        // Bumps in the spectrum make the vowel, and move as the mouth opens
                        const float open = float(i) / float(n);
                        const auto bump = [&](float centre, float width) { const float x = (hz - centre) / width; return std::exp(-x * x); };
                        vowel = bump(320 + 480 * open, 170) + 0.45f * bump(850 + 450 * open, 220) + 0.08f * open * bump(2700, 500);
                        vibrato = 1.f + 0.004f * fastSine(wobble * float(i) / m->rate);
                    }
                    const float v = fastSine(phase) * vowel;
                    phase += hz * vibrato / m->rate;
                    phase -= std::floor(phase);
                    m->side[0][size_t(i)] += v * left;
                    m->side[1][size_t(i)] += v * right;
                }
            }
        }
        m->normalize();
        return std::shared_ptr<const Material>(m);
    }();
    return sound;
}

class GranularInstrument : public kit::InstrumentProcessor {
    static constexpr int VOICES = 12, GRAINS = 24;
    struct Grain {
        bool active = false;
        double pos = 0, step = 1;       // frames of the sound
        float at = 0, by = 0;           // progress along the grain, 0..1
        float left = 0, right = 0;
    };
    struct Voice {
        bool active = false, held = false;
        int tag = 0;
        float key = 60;
        unsigned age = 0;
        float velocity = 1, left = 1, right = 1;
        double travelled = 0;           // seconds of the sound, since the note began
        double next = 0;                // samples until the next grain
        std::array<Grain, GRAINS> grains;
        Adsr amp;
        Svf filter[2];
        Rng random;                     // its own: the other notes and the size of the blocks change nothing
        float chance() { return (random.next() + 1.f) * 0.5f; }
    };
    std::array<Voice, VOICES> m_voices;
    unsigned m_age = 0;
    Rng m_random;

    // The sound that plays, and the one that waits for the audio thread to take it: it leaves the
    // old one in its place, to be freed by the thread that brings the next one
    std::shared_ptr<const Material> m_sound = choir(), m_waiting;
    std::atomic<bool> m_fresh { false };
    std::mutex m_mutex;

    void takeSound() {
        if (!m_fresh.load(std::memory_order_acquire)) return;
        std::unique_lock lock(m_mutex, std::try_to_lock);
        if (!lock) return;              // it is being written: at the next block
        std::swap(m_sound, m_waiting);
        m_fresh = false;
        for (Voice& v : m_voices) for (Grain& g : v.grains) g.active = false;
    }

    static float window(int shape, float x) {
        switch (shape) {
        case 1: return x < 0.04f ? x * 25.f : std::exp(-(x - 0.04f) * 5.f) * std::min(1.f, (1.f - x) * 8.f);
        case 2: return x > 0.96f ? (1.f - x) * 25.f : std::exp((x - 0.96f) * 5.f) * std::min(1.f, x * 8.f);
        case 3: return std::min({ 1.f, x * 20.f, (1.f - x) * 20.f });
        default: { const float s = fastSine(x * 0.5f); return s * s; }
        }
    }

    void startGrain(Voice& v, float size) {
        using namespace GrainP;
        const auto free = std::find_if(v.grains.begin(), v.grains.end(), [](const Grain& g) { return !g.active; });
        if (free == v.grains.end()) return;
        const Material& s = *m_sound;
        const float* p = m_p;
        float key = v.key - p[Root] + p[Transpose] + p[Fine] * 0.01f + bend() + v.random.next() * p[Scatter];
        if (const float octave = v.chance(); octave < p[Octaves]) key += octave < p[Octaves] * 0.3f ? -12.f : 12.f;
        const double step = std::exp2(std::clamp(double(key), -96.0, 96.0) / 12.0) * s.rate / m_sr;
        // The grain is centred on its place, and stays inside the sound
        const double length = std::max(1.0, double(size) * m_sr), span = length * step, all = s.frames();
        double place = p[Position] * all + v.travelled * s.rate + double(v.random.next()) * p[Spray] * s.rate;
        place -= std::floor(place / all) * all;
        double from = place - span * 0.5;
        from = span >= all - 4 ? 0 : std::clamp(from, 0.0, all - 4 - span);
        const bool backwards = v.chance() < p[Reverse];
        Grain& g = *free;
        g.active = true;
        g.pos = backwards ? from + std::min(span, all - 4) : from;
        g.step = backwards ? -step : step;
        g.at = 0;
        g.by = float(1.0 / length);
        panGains(v.random.next() * p[Width], g.left, g.right);
    }

public:
    void reset() override {
        for (Voice& v : m_voices) { v.active = false; v.amp.kill(); for (Grain& g : v.grains) g.active = false; }
        m_random = {};
    }
    void setSound(const kit::Sound& sound) override {
        std::shared_ptr<const Material> next = choir();
        if (sound.samples > 16) {
            auto m = std::make_shared<Material>();
            m->rate = sound.sampleRate;
            m->side[0].assign(sound.left, sound.left + sound.samples);
            m->side[1].assign(sound.right, sound.right + sound.samples);
            m->normalize();
            next = std::move(m);
        }
        std::shared_ptr<const Material> old;    // freed after the lock
        std::lock_guard lock(m_mutex);
        old = std::exchange(m_waiting, std::move(next));
        m_fresh = true;
    }

protected:
    void noteOn(const kit::NoteEvent& e) override {
        using namespace GrainP;
        takeSound();
        Voice* v = nullptr;
        for (auto& c : m_voices) if (!c.active) { v = &c; break; }
        if (!v) { v = &m_voices[0]; for (auto& c : m_voices) if (c.age < v->age) v = &c; }
        if (!v->active) { v->amp.kill(); for (Svf& f : v->filter) f.reset(); for (Grain& g : v->grains) g.active = false; }
        v->active = v->held = true;
        v->tag = e.voiceTag;
        v->key = e.pitch();
        v->age = ++m_age;
        v->velocity = e.velocity;
        v->random.fork(m_random);
        panGains(e.pan, v->left, v->right);
        v->travelled = 0;
        v->next = 0;
        v->amp.setup(m_sr, m_p[Attack], m_p[Decay], m_p[Sustain], m_p[Release]);
        v->amp.gate(true);
    }
    void noteOff(const kit::NoteEvent& e) override {
        for (auto& v : m_voices) if (v.active && v.held && v.tag == e.voiceTag) { v.held = false; v.amp.gate(false); }
    }
    void render(float* L, float* R, int n) override {
        using namespace GrainP;
        takeSound();
        const float* p = m_p;
        const Material& s = *m_sound;
        const int shape = std::clamp(int(p[Shape]), 0, 3), last = s.frames() - 1;
        // Grains pile up at random: twice as many are only 1.4 times louder
        static constexpr float level[] = { 1.f, 1.5f, 1.5f, 0.75f };
        const float volume = p[Volume] * p[Volume] * 0.9f * level[shape] / std::sqrt(std::max(1.f, p[Density] * 0.5f));
        const bool filtered = p[Cutoff] < 19900.f;
        const double between = double(p[Size]) * m_sr / std::max(1.f, p[Density]);

        for (auto& v : m_voices) {
            if (!v.active) continue;
            if (filtered) for (Svf& f : v.filter) f.set(m_sr, p[Cutoff], p[Resonance] * 0.95f);
            for (int i = 0; i < n; ++i) {
                v.next -= 1;
                if (v.next <= 0) {
                    startGrain(v, p[Size]);
                    // Not too regular: an even stream would hum at the speed of the grains
                    v.next += std::max(16.0, between * (1.0 + 0.45 * v.random.next()));
                }
                v.travelled += double(p[Speed]) / m_sr;
                float l = 0, r = 0;
                for (Grain& g : v.grains) {
                    if (!g.active) continue;
                    const int k = std::clamp(int(g.pos), 0, last), a = std::max(k - 1, 0), c = std::min(k + 1, last), d = std::min(k + 2, last);
                    const float x = float(g.pos - k), w = window(shape, g.at);
                    const auto read = [&](const std::vector<float>& y) {
                        const float y0 = y[size_t(a)], y1 = y[size_t(k)], y2 = y[size_t(c)], y3 = y[size_t(d)];
                        return ((0.5f * (y3 - y0) + 1.5f * (y1 - y2)) * x + y0 - 2.5f * y1 + 2.f * y2 - 0.5f * y3) * x * x + 0.5f * (y2 - y0) * x + y1;
                    };
                    l += read(s.side[0]) * w * g.left;
                    r += read(s.side[1]) * w * g.right;
                    g.pos += g.step;
                    g.at += g.by;
                    if (g.at >= 1.f) g.active = false;
                }
                if (filtered) { l = v.filter[0].process(l); r = v.filter[1].process(r); }
                const float gain = v.amp.next() * volume * (0.25f + 0.75f * v.velocity);
                L[i] += l * gain * v.left;
                R[i] += r * gain * v.right;
                if (!v.amp.active()) { v.active = false; break; }
            }
        }
    }
};

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar Granular", "Instrument|Synth", { 0x7D21A4E6, 0x5B0C4F93, 0xA8E37C12, 0x46D9F05B }, true, false, "",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::plugins::table(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::plugins::GranularInstrument()); } } })
