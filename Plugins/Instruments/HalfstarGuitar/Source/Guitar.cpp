// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Guitar — VST3 plugin built with the Halfstar Plugin Kit.
//
// Nothing is recorded here. Each string is a wave that runs from one end to the other and back, and
// loses a little of its light at each turn. A pick pulls it aside and lets it go: where it does so, and
// how hard, is most of the sound. A magnet listens at one place of an electric string; the wood of an
// acoustic guitar answers to all of them.
#include "halfstar/kit/Dsp.h"
#include "halfstar/kit/Vst3Plugin.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace halfstar::plugins {

using namespace halfstar::dsp;

namespace GuitarP { enum { Model, Pick, Place, Pickup, Body, Ring, Bright, Palm, Release, Play, Strum, Way, Slide, Vibrato, Touch, Noises, Double, Tone, Volume, Count }; }

static const kit::ParamTable& table() {
    using namespace kit;
    static const ParamTable t = {
        C("Guitar", { "Electric", "Steel strings", "Nylon strings", "Bass" }, 0, "Guitar"),
        P("Pick", 0, 1, 0.55f, Kind::Linear, "%", "Guitar"),
        P("Place", 0.04f, 0.5f, 0.16f, Kind::Linear, "%", "Guitar"),
        P("Pickup", 0, 1, 0.45f, Kind::Linear, "%", "Guitar"),
        P("Body", 0, 1, 0.5f, Kind::Linear, "%", "Guitar"),
        P("Ring", 0.2f, 4, 1, Kind::Log, "x", "Strings"),
        P("Brightness", 0, 1, 0.6f, Kind::Linear, "%", "Strings"),
        P("Palm", 0, 1, 0, Kind::Linear, "%", "Strings"),
        P("Release", 0.02f, 2, 0.12f, Kind::Log, "s", "Strings"),
        C("Play", { "Chords", "Lead" }, 0, "Hands"),
        P("Strum", 0, 60, 9, Kind::Linear, "ms", "Hands"),
        C("Way", { "Down", "Up", "Down and up" }, 0, "Hands"),
        P("Slide", 0.005f, 0.6f, 0.05f, Kind::Log, "s", "Hands"),
        P("Vibrato", 0, 1, 0.1f, Kind::Linear, "%", "Hands"),
        P("Touch", 0, 1, 0.8f, Kind::Linear, "%", "Hands"),
        P("Noises", 0, 1, 0.3f, Kind::Linear, "%", "Output"),
        P("Double", 0, 1, 0, Kind::Linear, "%", "Output"),
        P("Tone", 800, 16000, 12000, Kind::Log, "Hz", "Output"),
        P("Volume", 0, 1, 0.7f, Kind::Linear, "%", "Output"),
    };
    return t;
}

class Guitar : public kit::InstrumentProcessor {
    static constexpr int VOICES = 10, LINE = 8192, SMOOTH = 4, HELD = 32;

    // What each guitar is made of: how long an A at 110 Hz rings (seconds), how much light a turn takes
    // away, how stiff the string is
    struct Make { float ring, dull, stiff; };
    static constexpr Make MAKES[4] = { { 7, 0.30f, -0.12f }, { 5, 0.26f, -0.2f }, { 3, 0.55f, -0.04f }, { 9, 0.42f, -0.35f } };

    struct String {
        std::vector<float> line;
        int at = 0;
        float low = 0, length = 0;                  // length: samples of a turn, as it is now
        std::array<float, SMOOTH> in {}, out {};    // of the filters that make a stiff string
        int wait = -1;                              // samples before the pick; below 0: it was
        float cents = 0;
        void clear() { std::fill(line.begin(), line.end(), 0.f); low = length = 0; in.fill(0); out.fill(0); wait = -1; }
        float read(float late) const {
            const int whole = int(late);
            const float f = late - float(whole), x = f + 1, y = f - 1, z = f - 2;
            const auto l = [&](int i) { return line[size_t((at - whole + i) & (LINE - 1))]; };
            return -l(1) * f * y * z / 6 + l(0) * x * y * z / 2 - l(-1) * x * f * z / 2 + l(-2) * x * f * y / 6;
        }
    };
    struct Voice {
        int key = -1, age = 0;
        bool down = false, fresh = false, two = false;
        float pitch = 0, aim = 0, hard = 0, pan = 0, level = 0;
        float knock = 0, knockLow = 0, turn = 0;    // the noise of the pick; the vibrato
        std::array<String, 2> strings;
        Rng random;
    };
    std::array<Voice, VOICES> voices;
    struct Key { int key = -1; float pitch = 0, velocity = 0, pan = 0; };
    std::array<Key, HELD> held;                     // keys that are down, the last one at the end
    int heldCount = 0;
    float last = -1;                                // where the hand was
    bool up = false;                                // the next chord goes up
    int silent = 1 << 30;                           // samples since the last chord
    Rng rng;
    std::array<std::array<Biquad, 7>, 2> wood;
    std::array<Biquad, 2> magnet;
    std::array<float, 2> dull {};
    int woodOf = -1;
    float magnetOf = -1;

    void pluck(Voice& v, String& s, float much, float kept = 0.35f) {
        using namespace GuitarP;
        const float hz = midiToHz(v.pitch + s.cents / 100), turn = std::min(m_sr / hz, float(LINE - 16));
        const int n = int(turn);
        // The string is pulled aside at one place: when it is let go, the part behind the pick runs one
        // way and the rest the other. A soft finger rounds the corner
        const float place = std::clamp(m_p[Place] * (1 + 0.08f * v.random.next()), 0.03f, 0.5f), scale = 0.5f * std::pow(place * (1 - place), -0.35f);
        const float corner = 900 * std::exp2(4.6f * m_p[Pick] * (0.35f + 0.65f * v.hard) + 0.6f * v.hard), k = 1 - std::exp(-TWO_PI * std::min(corner, m_sr * 0.4f) / m_sr);
        const float grit = 0.12f * m_p[Pick] * m_p[Noises];
        // What still rings is stopped by the pick, not by a finger that falls on the string
        for (int i = 0; i < n + 8; ++i) s.line[size_t((s.at - i) & (LINE - 1))] *= kept;
        float a = 0, b = 0;
        for (int round = 0; round < 2; ++round)
            for (int i = 0; i < n; ++i) {
                const float x = (float(i) < place * float(n) ? 1 - place : -place) * scale;
                a += (x - a) * k;
                b += (a - b) * k;
                if (round) s.line[size_t((s.at - n + i) & (LINE - 1))] += (b + grit * v.random.next()) * much;
            }
        v.level = std::max(v.level, 0.5f * much);
        v.knock = std::max(v.knock, m_p[Noises] * m_p[Pick] * 0.12f * much);
    }
    void strike(Voice& v, const kit::NoteEvent& e) {
        using namespace GuitarP;
        const float touch = m_p[Touch];
        v.key = e.key;
        v.aim = v.pitch = e.pitch();
        v.hard = 1 - touch + touch * std::clamp(e.velocity, 0.02f, 1.f);
        v.pan = std::clamp(e.pan, -1.f, 1.f);
        v.down = v.fresh = true;
        v.age = 0;
        v.turn = 0;
        v.random.fork(rng);
    }
    Voice& free(int key) {
        for (auto& v : voices) if (v.key == key) return v;
        for (auto& v : voices) if (v.key < 0) return v;
        Voice* quiet = &voices[0];
        for (auto& v : voices) if (v.level * (v.down ? 4.f : 1.f) < quiet->level * (quiet->down ? 4.f : 1.f)) quiet = &v;
        return *quiet;
    }
    void forget(int key) {
        int to = 0;
        for (int i = 0; i < heldCount; ++i) if (held[size_t(i)].key != key) held[size_t(to++)] = held[size_t(i)];
        heldCount = to;
    }
    // The hand: the notes that came together are a chord, struck one string after the other
    void strum() {
        using namespace GuitarP;
        std::array<Voice*, VOICES> chord;
        size_t count = 0;
        for (auto& v : voices) if (v.fresh) { v.fresh = false; chord[count++] = &v; }
        if (!count) return;
        std::sort(chord.begin(), chord.begin() + long(count), [](const Voice* a, const Voice* b) { return a->pitch < b->pitch; });
        const int way = int(m_p[Way] + 0.5f);
        if (float(silent) > m_sr * 1.5f) up = false;        // after a pause, down again
        const bool rising = way == 1 || (way == 2 && up);
        if (count > 1) { up = !up; silent = 0; }
        const float step = m_p[Strum] * 0.001f * m_sr;
        for (size_t i = 0; i < count; ++i) {
            Voice& v = *chord[i];
            const float place = float(rising ? count - 1 - i : i);
            const bool two = m_p[Double] > 0.001f;
            if (!v.two && two) v.strings[1].clear();
            v.two = two;
            for (size_t s = 0; s < 2; ++s) {
                // The second guitar is another take: a little later, a little off
                String& string = v.strings[s];
                string.cents = s ? 4 + 3 * v.random.next() : 0;
                string.wait = s && !two ? -1 : int(place * step * (1 + 0.15f * v.random.next()) + (s ? m_sr * (0.012f + 0.005f * v.random.next()) : 0));
            }
        }
    }

public:
    void prepare(float s) override {
        for (auto& v : voices) for (auto& string : v.strings) string.line.assign(LINE, 0.f);
        kit::InstrumentProcessor::prepare(s);
    }
    void reset() override {
        for (auto& v : voices) { v.key = -1; v.level = v.knock = v.knockLow = 0; v.down = v.fresh = v.two = false; for (auto& s : v.strings) s.clear(); }
        heldCount = 0;
        last = -1;
        up = false;
        silent = 1 << 30;
        rng = {};
        woodOf = -1;
        magnetOf = -1;
        dull.fill(0);
        for (auto& w : wood) for (auto& f : w) f.reset();
        for (auto& f : magnet) f.reset();
    }

protected:
    void noteOn(const kit::NoteEvent& e) override {
        using namespace GuitarP;
        const bool lead = m_p[Play] > 0.5f;
        Voice* sounding = nullptr;
        if (lead) for (auto& v : voices) if (v.key >= 0 && v.down) sounding = &v;
        const bool tied = lead && sounding && heldCount > 0;
        forget(e.key);
        if (heldCount == HELD) forget(held[0].key);
        held[size_t(heldCount++)] = { e.key, e.pitch(), e.velocity, e.pan };
        if (tied) {         // the finger falls on the string that rings already
            sounding->key = e.key;
            sounding->aim = e.pitch();
            sounding->pan = std::clamp(e.pan, -1.f, 1.f);
            sounding->age = 0;
            for (size_t s = 0; s < (sounding->two ? 2u : 1u); ++s) pluck(*sounding, sounding->strings[s], 0.45f * (0.3f + 0.7f * e.velocity), 0.95f);
            last = e.pitch();
            return;
        }
        if (lead) for (auto& v : voices) if (v.key >= 0 && v.key != e.key) v.down = false;       // one string
        Voice& v = free(e.key);
        if (v.key != e.key) { for (auto& s : v.strings) s.clear(); v.level = v.knock = v.knockLow = 0; }
        strike(v, e);
        if (e.slide && last >= 0) v.pitch = last;       // the finger comes from where it was
        last = e.pitch();
    }
    void noteOff(const kit::NoteEvent& e) override {
        using namespace GuitarP;
        forget(e.key);
        const bool lead = m_p[Play] > 0.5f;
        for (auto& v : voices) {
            if (v.key != e.key || !v.down) continue;
            if (lead && heldCount > 0) {        // pulled off: back to the finger that is still there
                const Key& back = held[size_t(heldCount - 1)];
                bool other = false;
                for (const auto& o : voices) other |= &o != &v && o.key == back.key && o.down;
                if (!other) {
                    v.key = back.key;
                    v.aim = back.pitch;
                    for (size_t s = 0; s < (v.two ? 2u : 1u); ++s) pluck(v, v.strings[s], 0.45f * v.hard, 0.95f);
                    continue;
                }
            }
            v.down = false;
            v.knock = std::max(v.knock, m_p[Noises] * 0.012f);
        }
    }
    void render(float* L, float* R, int n) override {
        using namespace GuitarP;
        strum();
        silent = std::min(silent + n, 1 << 30);
        const int model = std::clamp(int(m_p[Model] + 0.5f), 0, 3);
        const Make make = MAKES[size_t(model)];
        const bool acoustic = model == 1 || model == 2;
        if (woodOf != model) {
            static constexpr float STEEL[7][2] = { { 102, 9 }, { 204, 11 }, { 385, 12 }, { 560, 12 }, { 830, 10 }, { 1450, 6 }, { 2900, 2.5f } };
            static constexpr float NYLON[7][2] = { { 96, 8 }, { 188, 10 }, { 345, 11 }, { 470, 11 }, { 690, 10 }, { 1100, 6 }, { 2100, 2.5f } };
            for (auto& side : wood) for (size_t i = 0; i < 7; ++i) { const auto& m = model == 2 ? NYLON[i] : STEEL[i]; side[i].set(Biquad::BandPass, m_sr, m[0], m[1]); }
            woodOf = model;
        }
        // The magnet and its cable, whose resonance is heard: nearer to the bridge it is sharper
        const float peak = (model == 3 ? 2100.f : 3000.f) * std::exp2(0.7f * m_p[Pickup]);
        if (magnetOf != peak) { magnetOf = peak; for (auto& f : magnet) f.set(Biquad::LowPass, m_sr, peak, 1.3f); }
        static constexpr float WOOD[7] = { 1.5f, 1.3f, 0.8f, 0.7f, 0.55f, 0.5f, 0.6f };

        const float bent = bend(), palm = m_p[Palm], body = m_p[Body];
        const float ear = 0.055f + 0.2f * (1 - m_p[Pickup]);       // of the length of the string, from the bridge
        const float soft = 1 - std::exp(-TWO_PI * std::min(m_p[Tone], m_sr * 0.45f) / m_sr);
        const float volume = m_p[Volume] * m_p[Volume] * (acoustic ? 1.4f : 0.85f);
        const float wide = std::min(1.f, m_p[Double] * 1.6f), second = std::min(1.f, m_p[Double] * 2);
        constexpr int PART = 32;
        std::array<std::array<float, PART>, 2> mix;
        for (int from = 0; from < n; from += PART) {
            const int many = std::min(PART, n - from);
            for (auto& side : mix) side.fill(0);
            for (auto& v : voices) {
                if (v.key < 0) continue;
                // The finger goes to its place, and rocks there once the note is held
                const float near = 1 - std::exp(-float(many) / (std::max(0.002f, m_p[Slide] * 0.4f) * m_sr));
                v.pitch += (v.aim - v.pitch) * near;
                if (std::abs(v.aim - v.pitch) < 0.002f) v.pitch = v.aim;
                v.turn += 5.3f * float(many) / m_sr;
                if (v.turn >= 1) v.turn -= 1;
                const float settled = std::clamp((float(v.age) / m_sr - 0.18f) / 0.3f, 0.f, 1.f);
                const float pitch = v.pitch + bent + m_p[Vibrato] * 0.55f * settled * fastSine(v.turn);
                float most = 0;
                bool waits = false;
                for (size_t which = 0; which < (v.two ? 2u : 1u); ++which) {
                    String& s = v.strings[which];
                    const float hz = std::min(midiToHz(pitch + s.cents / 100), m_sr * 0.2f), w = TWO_PI * hz / m_sr, whole = m_sr / hz;
                    // Light goes first, sooner under a palm and on old strings. High notes turn more often
                    const float high = std::clamp((pitch - 40) / 48, 0.f, 1.f);
                    const float dark = std::min(0.92f, make.dull * (1.7f - 1.4f * m_p[Bright]) * (1 - 0.82f * high) + 0.3f * palm * (1 - 0.6f * high));
                    const float stiff = make.stiff * (1 - 0.8f * high);
                    const float late = std::atan2(dark * std::sin(w), 1 - dark * std::cos(w)) / w + SMOOTH * (1 - 2 * std::atan2(stiff * std::sin(w), 1 + stiff * std::cos(w)) / w);
                    const float ring = make.ring * m_p[Ring] * std::exp2(-1.9f * high), muted = ring * std::pow(0.3f / ring, palm);
                    const float time = v.down ? std::max(0.03f, std::min(ring, muted)) : std::min(std::max(0.02f, m_p[Release]), std::min(ring, muted));
                    const float seen = (1 - dark) / std::sqrt(1 - 2 * dark * std::cos(w) + dark * dark);     // what the filter leaves of the note itself
                    const float back = std::min(0.99998f, std::pow(10.f, -3 * whole / (time * m_sr)) / seen) * (1 - dark);
                    const float length = std::clamp(whole - late, 3.f, float(LINE - 16));
                    if (s.length <= 0) s.length = length;
                    const float step = (length - s.length) / float(many);
                    const float place = which ? wide : v.two ? -wide : 0.f;
                    const float gain = (which ? second : 1.f) * (v.two ? 1 / std::sqrt(1 + second * second * 0.6f) : 1.f);
                    const float l = gain * (1 - std::max(0.f, v.pan)) * (1 - std::max(0.f, place)), r = gain * (1 + std::min(0.f, v.pan)) * (1 + std::min(0.f, place));
                    for (int i = 0; i < many; ++i) {
                        if (s.wait >= 0 && s.wait-- == 0) { pluck(v, s, v.hard); v.age = -i; }
                        waits |= s.wait >= 0;
                        s.length += step;
                        const float y = s.read(s.length);
                        float x = y;
                        for (size_t k = 0; k < SMOOTH; ++k) {
                            const float out = stiff * (x - s.out[k]) + s.in[k];
                            s.in[k] = x;
                            s.out[k] = out;
                            x = out;
                        }
                        s.low = x * back + s.low * dark;
                        s.line[size_t(s.at & (LINE - 1))] = s.low;
                        s.at = (s.at + 1) & (LINE - 1);
                        // A magnet hears the wave when it goes, and again when it comes back
                        const float heard = acoustic ? y : (y - s.read(std::max(1.f, s.length * ear))) * 0.8f;
                        most = std::max(most, std::abs(y));
                        mix[0][size_t(i)] += heard * l;
                        mix[1][size_t(i)] += heard * r;
                    }
                }
                if (v.knock > 1e-5f) {
                    const float keep = std::exp(-1 / (0.004f * m_sr)), l = 1 - std::max(0.f, v.pan), r = 1 + std::min(0.f, v.pan);
                    for (int i = 0; i < many; ++i) {
                        const float x = v.random.next() * v.knock;
                        v.knockLow += (x - v.knockLow) * 0.35f;
                        v.knock *= keep;
                        mix[0][size_t(i)] += (x - v.knockLow) * l;
                        mix[1][size_t(i)] += (x - v.knockLow) * r;
                    }
                }
                v.age += many;
                v.level = std::max(most, v.level * 0.9f);
                if (!waits && (v.level < 2e-5f || (!v.down && v.level < 1e-4f))) { v.key = -1; v.level = 0; v.down = false; for (auto& s : v.strings) s.clear(); }
            }
            float* const io[2] = { L + from, R + from };
            for (size_t ch = 0; ch < 2; ++ch) for (int i = 0; i < many; ++i) {
                const float x = mix[ch][size_t(i)];
                float y;
                if (acoustic) {
                    y = x * (0.75f - 0.25f * body);
                    for (size_t b = 0; b < 7; ++b) y += wood[ch][b].process(x, 0) * WOOD[b] * body;
                } else {
                    y = magnet[ch].process(x, 0);
                    if (body > 0) y += (wood[ch][1].process(x, 0) + wood[ch][2].process(x, 0)) * 0.35f * body;     // a hollow one rings a little
                }
                dull[ch] += (y - dull[ch]) * soft;
                io[ch][i] += dull[ch] * volume;
            }
        }
    }
};

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar Guitar", "Instrument|Guitar", { 0x5E31C7A2, 0x9D064F1B, 0x82B7E93C, 0x4A6D10F5 }, true, false, "",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::plugins::table(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::plugins::Guitar()); } } })
