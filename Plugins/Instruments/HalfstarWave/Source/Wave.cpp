// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Wave — VST3 instrument built with the Halfstar Plugin Kit.
#include "WaveTables.h"
#include "halfstar/kit/Dsp.h"
#include "halfstar/kit/Vst3Plugin.h"

#include <array>
#include <utility>

namespace halfstar::plugins {

using namespace halfstar::dsp;

namespace WaveP {
constexpr int SLOTS = 4;            // of modulation
enum { TableA, PositionA, TuneA, FineA, LevelA,
       TableB, PositionB, TuneB, FineB, LevelB,
       Unison, Detune, Width, Sub, Noise,
       FilterType, Cutoff, Resonance, Drive, KeyFollow,
       Attack, Decay, Sustain, Release,
       Attack2, Decay2, Sustain2, Release2,
       Shape1, Rate1, Speed1, Restart1,
       Shape2, Rate2, Speed2, Restart2,
       FirstSlot, Glide = FirstSlot + 3 * SLOTS, Mono, Count };
}
// What moves, and what is moved
enum Source { NoSource, Lfo1, Lfo2, Env2, Velocity, KeySource, Chance, SOURCES };
enum Target { NoTarget, ToPositionA, ToPositionB, ToBoth, ToCutoff, ToPitch, ToBalance, ToPan, ToVolume, TARGETS };

static const kit::ParamTable& table() {
    using namespace kit;
    static const ParamTable t = [] {
        const std::vector<std::string> shapes = { "Sine", "Triangle", "Ramp down", "Ramp up", "Square", "Random" };
        const std::vector<std::string> rates = { "Free", "1/32", "1/16", "1/8 triplet", "1/8", "1/4", "1/2", "1 bar", "2 bars", "4 bars" };
        ParamTable p = {
            C("Table A", WaveTables::names(), 0, "Oscillator A"),
            P("Position A", 0, 1, 0.5f, Kind::Linear, "%", "Oscillator A"),
            P("Tune A", -36, 36, 0, Kind::Int, "st", "Oscillator A"),
            P("Fine A", -50, 50, 0, Kind::Linear, "ct", "Oscillator A"),
            P("Level A", 0, 1, 0.8f, Kind::Linear, "%", "Oscillator A"),
            C("Table B", WaveTables::names(), 0, "Oscillator B"),
            P("Position B", 0, 1, 0.5f, Kind::Linear, "%", "Oscillator B"),
            P("Tune B", -36, 36, 0, Kind::Int, "st", "Oscillator B"),
            P("Fine B", -50, 50, 0, Kind::Linear, "ct", "Oscillator B"),
            P("Level B", 0, 1, 0, Kind::Linear, "%", "Oscillator B"),
            P("Unison", 1, 7, 1, Kind::Int, "voices", "Voices"),
            P("Detune", 0, 100, 15, Kind::Linear, "ct", "Voices"),
            P("Width", 0, 1, 0.7f, Kind::Linear, "%", "Voices"),
            P("Sub", 0, 1, 0, Kind::Linear, "%", "Voices"),
            P("Noise", 0, 1, 0, Kind::Linear, "%", "Voices"),
            C("Filter", { "Low-pass", "Low-pass steep", "High-pass", "Band-pass" }, 0, "Filter"),
            P("Cutoff", 30, 20000, 12000, Kind::Log, "Hz", "Filter"),
            P("Resonance", 0, 1, 0.1f, Kind::Linear, "%", "Filter"),
            P("Drive", 0, 1, 0, Kind::Linear, "%", "Filter"),
            P("Key follow", 0, 1, 0.3f, Kind::Linear, "%", "Filter"),
            P("Attack", 0.001f, 8.f, 0.005f, Kind::Log, "s", "Volume"),
            P("Decay", 0.01f, 8.f, 0.6f, Kind::Log, "s", "Volume"),
            P("Sustain", 0, 1, 0.8f, Kind::Linear, "%", "Volume"),
            P("Release", 0.005f, 8.f, 0.3f, Kind::Log, "s", "Volume"),
            P("Attack 2", 0.001f, 8.f, 0.005f, Kind::Log, "s", "Envelope 2"),
            P("Decay 2", 0.01f, 8.f, 0.5f, Kind::Log, "s", "Envelope 2"),
            P("Sustain 2", 0, 1, 0, Kind::Linear, "%", "Envelope 2"),
            P("Release 2", 0.005f, 8.f, 0.3f, Kind::Log, "s", "Envelope 2"),
        };
        for (int i = 1; i <= 2; ++i) {
            const std::string n = " " + std::to_string(i), group = "LFO" + n;
            p.push_back(C("Shape" + n, shapes, 0, group));
            p.push_back(C("Rate" + n, rates, i == 1 ? 7 : 5, group));
            p.push_back(P("Speed" + n, 0.02f, 30, 2, Kind::Log, "Hz", group));
            p.push_back(B("Restart" + n, false, group));
        }
        const std::vector<std::string> sources = { "Nothing", "LFO 1", "LFO 2", "Envelope 2", "Velocity", "Key", "Chance" };
        const std::vector<std::string> targets = { "Nothing", "Position A", "Position B", "Both positions", "Cutoff", "Pitch", "Balance A-B", "Pan", "Volume" };
        for (int i = 1; i <= WaveP::SLOTS; ++i) {
            const std::string n = " " + std::to_string(i), group = "Movement" + n;
            p.push_back(C("From" + n, sources, 0, group));
            p.push_back(C("To" + n, targets, 0, group));
            p.push_back(P("Amount" + n, -1, 1, 0, Kind::Linear, "%", group));
        }
        p.push_back(P("Glide", 0.001f, 1.f, 0.001f, Kind::Log, "s", "Playing"));
        p.push_back(B("Mono", false, "Playing"));
        return p;
    }();
    return t;
}

class WaveInstrument : public kit::InstrumentProcessor {
public:
    WaveInstrument() : m_tables(WaveTables::get()) {}
    void reset() override {
        for (auto& v : m_voices) v = {};
        m_held.clear();
        m_held.reserve(128);
        m_beats = m_time = 0;
        m_block = -1;
        m_count = 0;
        m_rng = {};
    }

protected:
    static constexpr int MAX_UNISON = 7, STEP = 16;     // samples between two readings of what moves
    struct Oscillator { std::array<float, MAX_UNISON> phase {}; };
    struct Voice {
        bool active = false;
        int tag = 0, key = 60;
        float velocity = 1, now = 60, target = 60, chance = 0;
        float left = 1, right = 1;      // the pan of the note
        Oscillator a, b;
        float sub = 0;
        Adsr volume, second;
        std::array<Svf, 4> filter;      // left, right, and again for the steep one
        double seconds = 0, beats = 0;  // since the start of the note
        // where the moves are; they slide from one reading to the next
        float positionA = -1, positionB = 0, gainL = 0, gainR = 0, levelA = 0, levelB = 0;
        unsigned age = 0;
        Rng random;                     // its own: the other notes and the size of the blocks change nothing
    };

    void noteOn(const kit::NoteEvent& e) override {
        const bool mono = m_p[WaveP::Mono] >= 0.5f;
        if (mono) {
            Voice& v = m_voices[0];
            const bool legato = v.active && v.volume.stage != Adsr::Release && !m_held.empty();
            if (m_held.size() < m_held.capacity()) m_held.push_back({ e.voiceTag, e.pitch() });
            if (legato) {
                v.key = e.key;
                v.tag = e.voiceTag;
                v.target = e.pitch();
                if (m_p[WaveP::Glide] <= 0.002f && !e.slide) v.now = v.target;
                return;
            }
            start(v, e);
            return;
        }
        Voice* voice = nullptr;
        for (auto& v : m_voices) if (!v.active) { voice = &v; break; }
        if (!voice) {
            voice = &m_voices[0];
            for (auto& v : m_voices) if (v.age < voice->age) voice = &v;
        }
        start(*voice, e);
    }

    void noteOff(const kit::NoteEvent& e) override {
        // Whatever Mono says now: it may have been turned, or another preset chosen, since the note began
        std::erase_if(m_held, [&](const auto& h) { return h.first == e.voiceTag; });
        for (auto& v : m_voices) {
            if (!v.active || v.tag != e.voiceTag) continue;
            if (&v == &m_voices[0] && m_p && m_p[WaveP::Mono] >= 0.5f && !m_held.empty()) {       // back to the key that is still down
                v.tag = m_held.back().first;
                v.key = int(std::lround(m_held.back().second));
                v.target = m_held.back().second;
                if (m_p[WaveP::Glide] <= 0.002f) v.now = v.target;
            } else { v.volume.gate(false); v.second.gate(false); }
        }
    }

    void render(float* L, float* R, int n) override {
        if (!m_p) return;
        // The LFOs that do not restart follow the song, or go on by themselves when it is stopped
        if (m_ctx->playing && m_ctx->ppqPosition != m_block) { m_block = m_ctx->ppqPosition; m_beats = m_block; }
        for (auto& v : m_voices) if (v.active) renderVoice(v, L, R, n);
        m_beats += n * m_ctx->bpm / 60.0 / m_sr;
        m_time += n / double(m_sr);
    }

private:
    void start(Voice& v, const kit::NoteEvent& e) {
        using namespace WaveP;
        const bool stolen = v.active;
        const float from = v.volume.value;
        v.tag = e.voiceTag;
        v.key = e.key;
        const bool glides = stolen && m_p[Mono] >= 0.5f && (m_p[Glide] > 0.002f || e.slide);
        v.target = e.pitch();
        if (!glides) v.now = v.target;
        v.velocity = e.velocity;
        panGains(e.pan, v.left, v.right);
        v.chance = m_rng.next();
        v.random.fork(m_rng);
        v.age = ++m_count;
        v.seconds = v.beats = 0;
        v.volume.setup(m_sr, m_p[Attack], m_p[Decay], m_p[Sustain], m_p[Release]);
        v.second.setup(m_sr, m_p[Attack2], m_p[Decay2], m_p[Sustain2], m_p[Release2]);
        if (!stolen) {
            const bool several = m_p[Unison] >= 1.5f;
            for (int u = 0; u < MAX_UNISON; ++u) {
                v.a.phase[size_t(u)] = several ? std::abs(m_rng.next()) * 0.999f : 0.f;     // alone: always the same attack
                v.b.phase[size_t(u)] = several ? std::abs(m_rng.next()) * 0.999f : 0.f;
            }
            v.sub = 0;
            for (auto& f : v.filter) f.reset();
            v.positionA = -1;
        }
        // A voice that is taken from another note starts from where it is, without a click
        v.volume.value = stolen ? from : 0.f;
        v.second.value = 0;
        v.volume.gate(true);
        v.second.gate(true);
        v.active = true;
    }

    // ahead: seconds since the start of the block
    float lfo(const Voice& v, int which, double ahead) const {
        using namespace WaveP;
        const int base = which == 0 ? int(Shape1) : int(Shape2);
        static const double beats[] = { 0, 0.125, 0.25, 1.0 / 3, 0.5, 1, 2, 4, 8, 16 };
        const int rate = std::clamp(int(m_p[base + 1]), 0, 9);
        const bool restart = m_p[base + 3] >= 0.5f;
        const double at = rate == 0 ? (restart ? v.seconds : m_time + ahead) * double(m_p[base + 2])
                                    : (restart ? v.beats : m_beats + ahead * m_ctx->bpm / 60.0) / beats[rate];
        const double cycle = std::floor(at);
        const float x = float(at - cycle);
        switch (int(m_p[base])) {
        case 0: return fastSine(x);
        case 1: return x < 0.25f ? 4 * x : x < 0.75f ? 2 - 4 * x : 4 * x - 4;
        case 2: return 1 - 2 * x;
        case 3: return 2 * x - 1;
        case 4: return x < 0.5f ? 1.f : -1.f;
        default: {
            // the same number for the same cycle: every voice and every export hears the same one
            uint32_t h = uint32_t(int64_t(cycle)) * 2654435761u + uint32_t(which) * 40503u;
            h ^= h >> 15; h *= 2246822519u; h ^= h >> 13;
            return float(h) * (2.f / 4294967296.f) - 1.f;
        }
        }
    }

    void renderVoice(Voice& v, float* L, float* R, int n) {
        using namespace WaveP;
        const float* p = m_p;
        const int voices = std::clamp(int(p[Unison] + 0.5f), 1, MAX_UNISON);
        const float glide = std::exp(-float(STEP) / std::max(1.f, p[Glide] * m_sr * 0.4f));
        const int tables = int(WaveTables::names().size());
        const int tableA = std::clamp(int(p[TableA]), 0, tables - 1), tableB = std::clamp(int(p[TableB]), 0, tables - 1);
        const int type = int(p[FilterType]);
        const float driven = 1.f + p[Drive] * 7.f, undriven = 1.f / std::pow(driven, 0.6f);
        std::array<float, MAX_UNISON> cents {}, panL {}, panR {};
        for (int u = 0; u < voices; ++u) {
            const float t = voices == 1 ? 0.f : 2.f * float(u) / float(voices - 1) - 1.f;
            cents[size_t(u)] = t * p[Detune] / 2;
            panL[size_t(u)] = std::sqrt(0.5f * (1 - t * p[Width])) / std::sqrt(float(voices));
            panR[size_t(u)] = std::sqrt(0.5f * (1 + t * p[Width])) / std::sqrt(float(voices));
        }

        for (int at = 0; at < n; at += STEP) {
            const int m = std::min(STEP, n - at);
            // What moves, now
            std::array<float, SOURCES> from {};
            from[Lfo1] = lfo(v, 0, at / double(m_sr));
            from[Lfo2] = lfo(v, 1, at / double(m_sr));
            from[Env2] = v.second.value;
            from[Velocity] = v.velocity;
            from[KeySource] = std::clamp((float(v.key) - 60) / 36, -1.f, 1.f);
            from[Chance] = v.chance;
            std::array<float, TARGETS> move {};
            for (int s = 0; s < SLOTS; ++s) {
                const float* slot = p + FirstSlot + 3 * s;
                move[size_t(std::clamp(int(slot[1]), 0, TARGETS - 1))] += from[size_t(std::clamp(int(slot[0]), 0, SOURCES - 1))] * slot[2];
            }
            v.now = v.target + (v.now - v.target) * glide;
            const float pitch = v.now + bend() + move[ToPitch] * std::abs(move[ToPitch]) * 24;     // gentle at first: vibrato, then sirens
            const float positionA = std::clamp(p[PositionA] + move[ToPositionA] + move[ToBoth], 0.f, 1.f);
            const float positionB = std::clamp(p[PositionB] + move[ToPositionB] + move[ToBoth], 0.f, 1.f);
            const float balance = std::clamp(move[ToBalance], -1.f, 1.f);
            const float levelA = std::clamp(p[LevelA] * (1 - std::max(0.f, balance)), 0.f, 1.f);
            const float levelB = std::clamp(p[LevelB] + std::max(0.f, balance) * p[LevelA], 0.f, 1.f) * (1 + std::min(0.f, balance));
            const float loud = std::clamp(1 + move[ToVolume], 0.f, 2.f) * (0.35f + 0.65f * v.velocity) * 0.5f;
            float gl, gr;
            panGains(move[ToPan], gl, gr);
            gl *= loud * v.left;
            gr *= loud * v.right;
            if (v.positionA < 0) { v.positionA = positionA; v.positionB = positionB; v.gainL = gl; v.gainR = gr; v.levelA = levelA; v.levelB = levelB; }
            const float hz = p[Cutoff] * std::exp2(move[ToCutoff] * 6 + p[KeyFollow] * (v.now - 60) / 12);
            for (size_t c = 0; c < v.filter.size(); ++c) v.filter[c].set(m_sr, hz, type == 1 && c >= 2 ? 0.25f : p[Resonance]);

            float l[STEP] = {}, r[STEP] = {};
            const auto oscillator = [&](Oscillator& o, int tab, float tune, float pos0, float pos1, float level0, float level1) {
                if (level0 <= 0 && level1 <= 0) return;
                const double highest = midiToHz(pitch + tune + p[Detune] / 200) / m_sr;
                const int level = WaveTables::levelFor(highest), size = WaveTables::sizeOf(level);
                const float f0 = pos0 * (WaveTables::FRAMES - 1), f1 = pos1 * (WaveTables::FRAMES - 1);
                const int frame = std::clamp(int((f0 + f1) * 0.5f), 0, WaveTables::FRAMES - 2);
                const float* x = m_tables.frame(tab, frame, level);
                const float* y = m_tables.frame(tab, frame + 1, level);
                // A jump over several frames is made at once, between these two
                const float w0 = std::clamp(f0 - float(frame), 0.f, 1.f), dw = (std::clamp(f1 - float(frame), 0.f, 1.f) - w0) / float(m);
                const float dg = (level1 - level0) / float(m);
                for (int u = 0; u < voices; ++u) {
                    const float step = std::min(midiToHz(pitch + tune + cents[size_t(u)] / 100) / m_sr, 0.49f);
                    float phase = o.phase[size_t(u)], w = w0, g = level0;
                    const float pl = panL[size_t(u)], pr = panR[size_t(u)];
                    for (int i = 0; i < m; ++i) {
                        const float k = phase * float(size);
                        const int j = int(k);
                        const float f = k - float(j);
                        const float a = x[j] + (x[j + 1] - x[j]) * f, b = y[j] + (y[j + 1] - y[j]) * f;
                        const float s = (a + (b - a) * w) * g;
                        l[i] += s * pl;
                        r[i] += s * pr;
                        w += dw;
                        g += dg;
                        phase += step;
                        if (phase >= 1.f) phase -= 1.f;
                    }
                    o.phase[size_t(u)] = phase;
                }
            };
            oscillator(v.a, tableA, p[TuneA] + p[FineA] / 100, v.positionA, positionA, v.levelA, levelA);
            oscillator(v.b, tableB, p[TuneB] + p[FineB] / 100, v.positionB, positionB, v.levelB, levelB);
            if (p[Sub] > 0) {
                const float step = midiToHz(pitch - 12) / m_sr;
                for (int i = 0; i < m; ++i) {
                    const float s = fastSine(v.sub) * p[Sub] * 0.6f;
                    l[i] += s;
                    r[i] += s;
                    v.sub += step;
                    if (v.sub >= 1.f) v.sub -= 1.f;
                }
            }
            if (p[Noise] > 0) for (int i = 0; i < m; ++i) { l[i] += v.random.next() * p[Noise] * 0.25f; r[i] += v.random.next() * p[Noise] * 0.25f; }

            const int mode = type == 2 ? 1 : type == 3 ? 2 : 0;
            const float dl = (gl - v.gainL) / float(m), dr = (gr - v.gainR) / float(m);
            for (int i = 0; i < m; ++i) {
                float a = l[i], b = r[i];
                if (p[Drive] > 0) { a = softClip(a * driven) * undriven; b = softClip(b * driven) * undriven; }
                a = v.filter[0].process(a, mode);
                b = v.filter[1].process(b, mode);
                if (type == 1) { a = v.filter[2].process(a); b = v.filter[3].process(b); }
                v.second.next();
                const float amp = v.volume.next();
                v.gainL += dl;
                v.gainR += dr;
                L[at + i] += a * amp * v.gainL;
                R[at + i] += b * amp * v.gainR;
            }
            v.positionA = positionA; v.positionB = positionB;
            v.levelA = levelA; v.levelB = levelB;
            v.gainL = gl; v.gainR = gr;
            v.seconds += m / double(m_sr);
            v.beats += m * m_ctx->bpm / 60.0 / m_sr;
            if (!v.volume.active()) { v.active = false; return; }
        }
    }

    const WaveTables& m_tables;
    std::array<Voice, 16> m_voices;
    std::vector<std::pair<int, float>> m_held;    // tag and key of the notes that are down (mono)
    Rng m_rng;
    unsigned m_count = 0;
    double m_beats = 0, m_time = 0, m_block = -1;
};

// One cycle of an oscillator, for the editor
static bool picture(int which, const float* p, const kit::Sound&, float* out, int n) {
    if (which < 0 || which > 1) return false;
    const int base = which ? int(WaveP::TableB) : int(WaveP::TableA);
    const int table = std::clamp(int(p[base]), 0, int(WaveTables::names().size()) - 1);
    for (int i = 0; i < n; ++i) out[i] = WaveTables::get().read(table, p[base + 1], float(i) / float(n));
    return true;
}

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar Wave", "Instrument|Synth", { 0x98F6494A, 0xACA14852, 0x80B7022B, 0xF39DB149 }, true, false, "",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::plugins::table(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::plugins::WaveInstrument()); },
    halfstar::plugins::picture } })
