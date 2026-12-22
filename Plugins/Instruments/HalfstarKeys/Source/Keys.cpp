// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Keys — VST3 plugin built with the Halfstar Plugin Kit.
//
// Three pianos of the stage. A hammer strikes a metal tine, or a reed, or presses a string on an
// anvil. None of them is loud: a pickup hears how far the metal is from it, and that distance is where
// their voice comes from. Played softly it is a pure note; struck hard, the metal comes so close to
// the pickup that the note barks.
#include "halfstar/kit/Dsp.h"
#include "halfstar/kit/Vst3Plugin.h"

#include <array>
#include <cmath>

namespace halfstar::plugins {

using namespace halfstar::dsp;

namespace KeysP { enum { Model, Hammer, Bark, Bell, Warmth, Decay, Release, Mechanics, Touch, Rate, Amount, Drive, Tone, Volume, Count }; }

static const kit::ParamTable& table() {
    using namespace kit;
    static const ParamTable t = {
        C("Piano", { "Tines", "Reeds", "Strings" }, 0, "Piano"),
        P("Hammer", 0, 1, 0.45f, Kind::Linear, "%", "Piano"),
        P("Bark", 0, 1, 0.45f, Kind::Linear, "%", "Piano"),
        P("Bell", 0, 1, 0.45f, Kind::Linear, "%", "Piano"),
        P("Warmth", 0, 1, 0.5f, Kind::Linear, "%", "Piano"),
        P("Decay", 0.3f, 3, 1, Kind::Log, "x", "Keys"),
        P("Release", 0.02f, 2, 0.12f, Kind::Log, "s", "Keys"),
        P("Mechanics", 0, 1, 0.3f, Kind::Linear, "%", "Keys"),
        P("Touch", 0, 1, 0.8f, Kind::Linear, "%", "Keys"),
        P("Speed", 0.3f, 12, 4.5f, Kind::Log, "Hz", "Tremolo"),
        P("Depth", 0, 1, 0.25f, Kind::Linear, "%", "Tremolo"),
        P("Drive", 0, 1, 0.1f, Kind::Linear, "%", "Output"),
        P("Tone", 1000, 16000, 9000, Kind::Log, "Hz", "Output"),
        P("Volume", 0, 1, 0.7f, Kind::Linear, "%", "Output"),
    };
    return t;
}

class Keys : public kit::InstrumentProcessor {
    static constexpr int VOICES = 24, MODES = 4, LINE = 4096;
    struct Voice {
        int key = -1, model = 0, age = 0;
        bool down = false;
        float hz = 0, level = 0;      // level: how loud it still is, to know when it is over
        std::array<float, MODES> re {}, im {}, much {}, ratio {}, keep {};
        float damp = 1;
        // The hammer
        float knock = 0, knockKeep = 0, knockLow = 0;
        // The string
        std::vector<float> line;
        int at = 0;
        float low = 0;
        float before = 0, dc = 0;
        Rng random;
    };
    std::array<Voice, VOICES> voices;
    float trem = 0;
    std::array<float, 2> warm {}, dull {};
    Rng rng;

    static float read(const Voice& v, float late) {
        const int whole = int(late);
        const float f = late - float(whole);
        const float a = v.line[size_t((v.at - whole + 1) & (LINE - 1))], b = v.line[size_t((v.at - whole) & (LINE - 1))], c = v.line[size_t((v.at - whole - 1) & (LINE - 1))], d = v.line[size_t((v.at - whole - 2) & (LINE - 1))];
        const float x = f + 1, y = f - 1, z = f - 2;
        return -a * f * y * z / 6 + b * x * y * z / 2 - c * x * f * z / 2 + d * x * f * y / 6;
    }

public:
    void prepare(float s) override {
        for (auto& v : voices) v.line.assign(LINE, 0.f);
        kit::InstrumentProcessor::prepare(s);
    }
    void reset() override {
        for (auto& v : voices) { v.key = -1; v.level = 0; std::fill(v.line.begin(), v.line.end(), 0.f); }
        rng = {};
        trem = 0;
        warm.fill(0);
        dull.fill(0);
    }

protected:
    void noteOn(const kit::NoteEvent& e) override {
        using namespace KeysP;
        // The same key again strikes the same metal; else a free one, else the quietest
        Voice* v = nullptr;
        for (auto& o : voices) if (o.key == e.key) v = &o;
        if (!v) for (auto& o : voices) if (o.key < 0) { v = &o; break; }
        if (!v) { v = &voices[0]; for (auto& o : voices) if (o.level * (o.down ? 4.f : 1.f) < v->level * (v->down ? 4.f : 1.f)) v = &o; }
        const int model = std::clamp(int(m_p[Model] + 0.5f), 0, 2);
        const bool again = v->key == e.key && v->model == model;
        if (!again) { v->re.fill(0); v->im.fill(0); v->low = v->before = v->dc = 0; std::fill(v->line.begin(), v->line.end(), 0.f); }
        v->key = e.key;
        v->model = model;
        v->age = 0;
        v->down = true;
        v->hz = midiToHz(float(e.key));
        const float touch = m_p[Touch], hard = 1 - touch + touch * std::clamp(e.velocity, 0.02f, 1.f);
        const float high = std::clamp(float(e.key - 36) / 60, 0.f, 1.f), felt = m_p[Hammer];
        static constexpr float TINES[MODES] = { 1, 2.02f, 7.1f, 17.6f }, REEDS[MODES] = { 1, 2.01f, 6.2f, 14.9f };
        const float full = (model == 0 ? 12.f : 8.f) * std::exp2(-2.6f * high) * m_p[Decay];
        const float bright = std::pow(hard, 1.6f - felt) * (0.25f + 1.1f * felt);
        for (size_t m = 0; m < MODES; ++m) {
            v->ratio[m] = model == 0 ? TINES[m] : REEDS[m];
            const float time = m == 0 ? full : m == 1 ? full * 0.35f : m == 2 ? (0.35f + 0.8f * (1 - high)) * (model == 0 ? 1.f : 0.3f) : 0.12f;
            v->keep[m] = std::pow(10.f, -3 / (time * m_sr));
        }
        const float bell = m_p[Bell];
        v->much = { hard * 0.9f, hard * bright * 0.12f, bright * bell * (model == 0 ? 0.32f : 0.16f) * (1 - 0.4f * high), bright * bell * 0.12f * (1 - high) };
        // The hammer pushes the metal: its speed, not its place. A soft hammer stays longer
        for (size_t m = 0; m < MODES; ++m) v->im[m] += v->much[m];
        v->random.fork(rng);
        v->knock = m_p[Mechanics] * (0.05f + 0.35f * hard);
        v->knockKeep = std::exp(-1 / (0.006f * m_sr));
        v->knockLow = 0;
        v->damp = 1;
        if (model == 2) {
            // A string that is pressed on its anvil: a step, as sharp as the hammer is hard
            const float turn = m_sr / v->hz;
            const int n = std::min(int(turn), LINE - 8);
            const float strike = 0.12f + 0.1f * (1 - felt);
            float soft = 0;
            const float k = std::clamp(0.12f + 0.8f * bright, 0.05f, 0.98f);
            for (int i = 0; i < n + 4; ++i) {
                const float place = float(i) / float(n);
                const float x = (place < strike ? place / strike : (1 - place) / (1 - strike)) - 0.5f + 0.25f * bright * v->random.next() * (place < strike ? 1.f : 0.2f);
                soft += (x - soft) * k;
                v->line[size_t((v->at - n - 3 + i) & (LINE - 1))] += soft * hard;
            }
        }
        v->level = 1;
    }
    void noteOff(const kit::NoteEvent& e) override {
        using namespace KeysP;
        for (auto& v : voices) if (v.key == e.key && v.down) {
            v.down = false;
            v.damp = std::pow(10.f, -3 / (m_p[Release] * m_sr));
            v.knock = std::max(v.knock, m_p[Mechanics] * 0.05f);
        }
    }
    void render(float* L, float* R, int n) override {
        using namespace KeysP;
        const float bent = std::exp2(bend() / 12), bark = m_p[Bark];
        const float step = m_p[Rate] / m_sr, amount = m_p[Amount];
        const float drive = m_p[Drive], k = 1 + drive * drive * 14;
        const float soft = 1 - std::exp(-TWO_PI * std::min(m_p[Tone], m_sr * 0.45f) / m_sr), deep = 1 - std::exp(-TWO_PI * 220 / m_sr), warmth = (m_p[Warmth] - 0.5f) * 1.8f;
        const float volume = m_p[Volume] * m_p[Volume] * 1.3f;
        constexpr int PART = 32;
        std::array<float, PART> mix;
        for (int from = 0; from < n; from += PART) {
            const int many = std::min(PART, n - from);
            mix.fill(0);
            for (auto& v : voices) {
                if (v.key < 0) continue;
                const float hz = v.hz * bent;
                float most = 0;
                if (v.model < 2) {
                    std::array<float, MODES> c, s;
                    for (size_t m = 0; m < MODES; ++m) {
                        const float f = hz * v.ratio[m], w = TWO_PI * f / m_sr, keep = v.keep[m] * v.damp;
                        const bool heard = f < m_sr * 0.42f;
                        c[m] = heard ? keep * std::cos(w) : 0;
                        s[m] = heard ? keep * std::sin(w) : 0;
                    }
                    // How close the metal comes to the pickup, and how far aside it stands
                    const float close = v.model == 0 ? 0.55f + 2.1f * bark : 0.62f + 0.33f * bark, aside = v.model == 0 ? 0.32f : 0.f;
                    const float level = v.model == 0 ? 0.62f / (0.6f + 0.6f * close) : 0.8f;
                    const float rise = 1 / (hz * TWO_PI / m_sr);
                    for (int i = 0; i < many; ++i) {
                        float x = 0;
                        for (size_t m = 0; m < MODES; ++m) {
                            const float re = v.re[m] * c[m] - v.im[m] * s[m];
                            v.im[m] = v.re[m] * s[m] + v.im[m] * c[m];
                            v.re[m] = re;
                            x += re;
                        }
                        float y;
                        if (v.model == 0) {
                            // A magnet: the field falls with the distance, and only its changes are heard
                            const float d = x * close + aside, field = 1 / (1 + 2.2f * d * d);
                            y = std::clamp((field - v.before) * rise, -4.f, 4.f) * 0.95f;
                            if (v.age + i == 0) y = 0;
                            v.before = field;
                        } else {
                            // A charged plate: the reed goes past it, one way more than the other
                            const float d = std::clamp(x * close, -0.92f, 0.92f);
                            y = d / (1 - d) * 0.75f;
                            v.dc += (y - v.dc) * 0.0012f;
                            y -= v.dc;
                        }
                        most = std::max(most, std::abs(y));
                        mix[size_t(i)] += y * level;
                    }
                } else {
                    const float turn = std::min(m_sr / hz, float(LINE - 8)), high = std::clamp(float(v.key - 36) / 60, 0.f, 1.f);
                    // A new string rings bright, one under the yarn does not ring at all
                    const float dullness = (0.35f - 0.25f * m_p[Hammer]) * (1 - 0.6f * high), w = TWO_PI * hz / m_sr;
                    const float late = std::atan2(dullness * std::sin(w), 1 - dullness * std::cos(w)) / w;
                    const float time = 5.f * std::exp2(-1.6f * high) * m_p[Decay];
                    const float back = std::pow(10.f, -3 * turn / (time * m_sr)) * (v.damp < 1 ? std::pow(v.damp, turn) : 1.f);
                    const float length = std::max(4.f, turn - late), second = std::max(2.f, length * (0.09f + 0.3f * (1 - m_p[Bell])));
                    const float level = 0.9f + bark;
                    for (int i = 0; i < many; ++i) {
                        const float y = read(v, length);
                        v.low = y + (v.low - y) * dullness;
                        v.line[size_t(v.at & (LINE - 1))] = v.low * back;
                        const float heard = y - read(v, second);
                        v.at = (v.at + 1) & (LINE - 1);
                        const float out = std::tanh(heard * level * 1.6f) * 0.5f;
                        most = std::max(most, std::abs(out));
                        mix[size_t(i)] += out;
                    }
                }
                if (v.knock > 1e-5f) for (int i = 0; i < many; ++i) {      // wood, felt and keys
                    v.knockLow += (v.random.next() * v.knock - v.knockLow) * 0.12f;
                    v.knock *= v.knockKeep;
                    mix[size_t(i)] += v.knockLow * 0.8f;
                }
                v.age += many;
                v.level = std::max(most, v.level * 0.9f);
                if (v.level < 2e-5f || (!v.down && v.level < 1e-4f)) { v.key = -1; v.level = 0; }
            }
            for (int i = 0; i < many; ++i) {
                float y = mix[size_t(i)];
                y = std::tanh(y * k * 0.7f) / 0.7f / std::pow(k, 0.62f);
                trem += step;
                if (trem >= 1) trem -= 1;
                const float move = amount * fastSine(trem);      // from one speaker to the other
                const float side[2] = { y * (1 - std::max(0.f, move)), y * (1 + std::min(0.f, move)) };
                float* const io[2] = { L + from + i, R + from + i };
                for (size_t ch = 0; ch < 2; ++ch) {
                    warm[ch] += (side[ch] - warm[ch]) * deep;
                    dull[ch] += (side[ch] + warm[ch] * warmth - dull[ch]) * soft;
                    *io[ch] += dull[ch] * volume;
                }
            }
        }
    }
};

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar Keys", "Instrument|Piano", { 0xB4F01E6D, 0x2C87D95A, 0xE36A40B8, 0x751DC2F9 }, true, false, "",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::plugins::table(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::plugins::Keys()); } } })
