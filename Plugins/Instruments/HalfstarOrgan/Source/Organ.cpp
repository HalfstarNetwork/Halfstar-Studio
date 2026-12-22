// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Organ — VST3 plugin built with the Halfstar Plugin Kit.
//
// Ninety-one wheels turn all the time, each with its note. A key does not make a sound: it closes nine
// contacts, one after the other, that let nine wheels be heard as loud as its drawbars say. Two keys
// share their wheels, as they do in the instrument, and nothing begins again when a key is pressed.
#include "halfstar/kit/Dsp.h"
#include "halfstar/kit/Vst3Plugin.h"

#include <array>
#include <cmath>

namespace halfstar::plugins {

using namespace halfstar::dsp;

namespace OrganP { enum { Bar16, Bar5, Bar8, Bar4, Bar2q, Bar2, Bar1t, Bar1f, Bar1, Strike, StrikeLevel, StrikeDecay, Click, Leak, Swirl, Depth, Drive, Tone, Volume, Count }; }

static const kit::ParamTable& table() {
    using namespace kit;
    static const auto bar = [](const char* name, int def) { return P(name, 0, 8, float(def), Kind::Int, "", "Drawbars"); };
    static const ParamTable t = {
        bar("16'", 8), bar("5 1/3'", 8), bar("8'", 8), bar("4'", 0), bar("2 2/3'", 0), bar("2'", 0), bar("1 3/5'", 0), bar("1 1/3'", 0), bar("1'", 0),
        C("Percussion", { "Off", "Second", "Third" }, 2, "Percussion"),
        P("Loudness", 0, 1, 0.6f, Kind::Linear, "%", "Percussion"),
        P("Fall", 0.08f, 2, 0.3f, Kind::Log, "s", "Percussion"),
        P("Key click", 0, 1, 0.35f, Kind::Linear, "%", "Wheels"),
        P("Leakage", 0, 1, 0.2f, Kind::Linear, "%", "Wheels"),
        C("Vibrato", { "Off", "Vibrato", "Chorus" }, 2, "Wheels"),
        P("Depth", 0, 1, 0.5f, Kind::Linear, "%", "Wheels"),
        P("Drive", 0, 1, 0.15f, Kind::Linear, "%", "Output"),
        P("Tone", 1000, 16000, 9000, Kind::Log, "Hz", "Output"),
        P("Volume", 0, 1, 0.7f, Kind::Linear, "%", "Output"),
    };
    return t;
}

class Organ : public kit::InstrumentProcessor {
    static constexpr int WHEELS = 91, LOWEST = 24, PART = 16;      // the first wheel is a C1
    // From the key to the wheel of each drawbar, in semitones
    static constexpr std::array<int, 9> REACH { -12, 7, 0, 12, 19, 24, 28, 31, 36 };
    struct Key { bool down = false; int since = 0; std::array<int, 9> closes {}; };
    std::array<Key, 128> keys;
    struct Wheel { float turns = 0, level = 0, wanted = 0; };
    std::array<Wheel, WHEELS> wheels;
    struct Hit { int wheel = -1; float level = 0; };
    std::array<Hit, 12> strikes;
    std::array<float, 12> tuned {};         // semitones, for the wheels of each note name
    int held = 0;
    DelayLine line;
    float swirl = 0, dull = 0, dcIn = 0, dcOut = 0;
    Rng rng;

    static int wheelOf(int key, int bar) {
        int w = key + REACH[size_t(bar)] - LOWEST;
        while (w < 0) w += 12;          // there are no wheels there: the octave next to it, as in the instrument
        while (w >= WHEELS) w -= 12;
        return w;
    }
    // Another tuning turns the wheels of a key a little faster or slower. The drawbars share them between
    // keys: those of a note that is held stay with it
    void retune(int key, float tune) {
        for (const int reach : REACH) {
            const int name = (key + reach + 12) % 12;
            bool taken = false;
            for (int k = name; k < 128; k += 12) taken |= k != key && keys[size_t(k)].since >= 0;
            if (!taken || name == key % 12) tuned[size_t(name)] = tune;
        }
    }
    // Loudness of a drawbar: three decibels a step
    static float pulled(float v) { return v < 0.5f ? 0.f : std::pow(10.f, (v - 8) * 0.15f); }

    void wire() {
        using namespace OrganP;
        std::array<float, 9> bar;
        for (size_t b = 0; b < 9; ++b) bar[b] = pulled(m_p[b]);
        for (auto& w : wheels) w.wanted = 0;
        for (int k = 0; k < 128; ++k) {
            Key& key = keys[size_t(k)];
            if (key.since < 0) continue;
            for (int b = 0; b < 9; ++b) {
                // The contacts close one after the other, and open the same way
                if (key.down ? key.since < key.closes[size_t(b)] : key.since >= key.closes[size_t(b)]) continue;
                wheels[size_t(wheelOf(k, b))].wanted += bar[size_t(b)];
            }
        }
        // The wheels next to a loud one are heard a little
        if (m_p[Leak] > 0) {
            float all = 0;
            for (const auto& w : wheels) all += w.wanted;
            const float some = std::min(all, 8.f) * m_p[Leak] * m_p[Leak] * 0.004f;
            if (some > 0) for (auto& w : wheels) w.wanted += some;
        }
    }

public:
    void reset() override {
        rng = {};
        for (auto& k : keys) { k = {}; k.since = -1; }
        // They were turning long before the song began
        for (int w = 0; w < WHEELS; ++w) wheels[size_t(w)] = { std::fmod(float(w) * 0.6180340f, 1.f), 0, 0 };
        strikes.fill({});
        tuned.fill(0);
        held = 0;
        line.resize(int(m_sr * 0.004f) + 8);
        swirl = dull = dcIn = dcOut = 0;
    }

protected:
    void noteOn(const kit::NoteEvent& e) override {
        using namespace OrganP;
        Key& k = keys[size_t(std::clamp(e.key, 0, 127))];
        const float spread = m_p[Click] * 0.006f * m_sr;
        retune(std::clamp(e.key, 0, 127), e.tune);
        for (int& c : k.closes) c = int(std::abs(rng.next()) * spread);
        if (!k.down) ++held;
        k.down = true;
        k.since = 0;
        // The percussion is struck by the first key of a chord: play it staccato to hear it each time
        const int kind = int(m_p[Strike] + 0.5f);
        if (kind && held == 1) sounding = 0;
        if (kind && sounding < int(m_sr * 0.03f)) {
            Hit* s = &strikes[0];
            for (auto& o : strikes) if (o.level < s->level) s = &o;
            *s = { wheelOf(std::clamp(e.key, 0, 127), kind == 1 ? 3 : 4), 1 };
        }
    }
    void noteOff(const kit::NoteEvent& e) override {
        Key& k = keys[size_t(std::clamp(e.key, 0, 127))];
        if (!k.down) return;
        k.down = false;
        k.since = 0;
        held = std::max(0, held - 1);
    }
    void render(float* L, float* R, int n) override {
        using namespace OrganP;
        const float bent = std::exp2(bend() / 12), click = m_p[Click];
        // A contact that closes at once is heard as a click
        const float move = 1 - std::exp(-1 / ((0.0002f + 0.004f * (1 - click) * (1 - click)) * m_sr));
        const float fall = std::exp(-6.9f / (m_p[StrikeDecay] * m_sr)), loud = m_p[StrikeLevel] * 2.2f;
        const int kind = int(m_p[Swirl] + 0.5f);
        const float turn = 6.9f / m_sr, depth = kind ? m_p[Depth] * 0.00055f * m_sr : 0.f, centre = 0.0007f * m_sr + 2;
        const float k = 1 + m_p[Drive] * m_p[Drive] * 9, lean = 0.12f * m_p[Drive];
        const float soft = 1 - std::exp(-TWO_PI * std::min(m_p[Tone], m_sr * 0.45f) / m_sr);
        const float volume = m_p[Volume] * m_p[Volume] * 0.42f;
        std::array<float, PART> x;
        for (int from = 0; from < n; from += PART) {
            const int many = std::min(PART, n - from);
            wire();
            x.fill(0);
            for (int w = 0; w < WHEELS; ++w) {
                Wheel& o = wheels[size_t(w)];
                const float step = midiToHz(float(LOWEST + w) + tuned[size_t((LOWEST + w) % 12)]) * bent / m_sr;
                if (o.wanted <= 0 && o.level < 1e-5f) { o.level = 0; o.turns += step * float(many); o.turns -= std::floor(o.turns); continue; }
                // Low wheels are not quite round, high ones are softer
                const float third = w < 12 ? 0.12f : 0.f, weight = w > 60 ? 1 - float(w - 60) * 0.012f : 1.f;
                for (int i = 0; i < many; ++i) {
                    o.level += (o.wanted - o.level) * move;
                    float y = fastSine(o.turns);
                    if (third > 0) y += third * fastSine(3 * o.turns);
                    x[size_t(i)] += weight * o.level * y;
                    o.turns += step;
                    if (o.turns >= 1) o.turns -= 1;
                }
            }
            for (auto& s : strikes) {
                if (s.level < 1e-4f || s.wheel < 0) { s.level = 0; continue; }
                const float step = midiToHz(float(LOWEST + s.wheel) + tuned[size_t((LOWEST + s.wheel) % 12)]) * bent / m_sr;
                float turns = wheels[size_t(s.wheel)].turns - step * float(many);
                for (int i = 0; i < many; ++i) { x[size_t(i)] += loud * s.level * fastSine(turns); turns += step; s.level *= fall; }
            }
            for (auto& key : keys) if (key.since >= 0) { key.since += many; if (!key.down && key.since > int(m_sr * 0.02f)) key.since = -1; }
            sounding = std::min(sounding + many, int(m_sr));
            for (int i = 0; i < many; ++i) {
                float y = x[size_t(i)] * 0.16f;
                line.push(y);
                if (kind) {
                    const float late = line.read(centre + depth * fastSine(swirl));
                    y = kind == 1 ? late : 0.6f * (y + late);
                    swirl += turn;
                    if (swirl >= 1) swirl -= 1;
                }
                y = (std::tanh(y * k + lean) - std::tanh(lean)) / std::pow(k, 0.6f);
                dcOut = y - dcIn + 0.9985f * dcOut;
                dcIn = y;
                dull += (dcOut - dull) * soft;
                const float out = dull * volume * 4;
                L[from + i] += out;
                R[from + i] += out;
            }
        }
    }

private:
    int sounding = 1 << 20;             // samples since the first key of the chord
};

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar Organ", "Instrument|Synth", { 0x61D8A2F4, 0xC93E07B5, 0x8E14F6D3, 0x2A7B50C9 }, true, false, "",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::plugins::table(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::plugins::Organ()); } } })
