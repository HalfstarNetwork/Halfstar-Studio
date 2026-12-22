// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Acoustic — VST3 plugin built with the Halfstar Plugin Kit.
#include "halfstar/kit/Dsp.h"
#include "halfstar/kit/Resources.h"
#include "halfstar/kit/Vst3Plugin.h"

#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"

#include <array>
#include <atomic>
#include <fstream>
#include <map>
#include <mutex>
#include <sstream>
#include <thread>

namespace halfstar::plugins {

using namespace halfstar::dsp;

namespace AcoP { enum { Instrument, Octave, Layer, Tone, Dynamics, Length, Attack, Release, Wow, WowRate, Width, Volume, Count }; }

static const char* const kInstruments[] = { "Piano", "Nylon guitar", "Upright bass", "Violins", "Cellos",
                                            "Flute", "Trumpet", "Harp", "Marimba", "Glockenspiel" };
constexpr int kInstrumentCount = int(std::size(kInstruments));

static const kit::ParamTable& table() {
    using namespace kit;
    static const ParamTable t = {
        C("Instrument", { std::begin(kInstruments), std::end(kInstruments) }, 0, "Sound"),
        P("Octave", -2, 2, 0, Kind::Int, "oct", "Sound"),
        P("Octave layer", 0, 1, 0, Kind::Linear, "%", "Sound"),
        P("Tone", 200, 20000, 20000, Kind::Log, "Hz", "Sound"),
        P("Dynamics", 0, 1, 0.6f, Kind::Linear, "%", "Sound"),
        P("Length", 0.05f, 10, 10, Kind::Log, "s", "Envelope"),
        P("Attack", 0.001f, 2, 0.001f, Kind::Log, "s", "Envelope"),
        P("Release", 0.01f, 5, 0.25f, Kind::Log, "s", "Envelope"),
        P("Wobble", 0, 1, 0, Kind::Linear, "%", "Character"),
        P("Wobble rate", 0.1f, 8, 0.7f, Kind::Log, "Hz", "Character"),
        P("Width", 0, 1, 0.5f, Kind::Linear, "%", "Output"),
        P("Volume", 0, 1, 0.7f, Kind::Linear, "%", "Output"),
    };
    return t;
}

// ---------------------------------------------------------------------------
// Recordings, shared by every instance of the plugin
// ---------------------------------------------------------------------------
struct Zone {
    int key = 60;
    float tune = 0;               // cents
    int loopStart = 0, loopEnd = 0;
    float gain = 1;
    int channels = 1, frames = 0;
    double rate = 44100;
    std::vector<short> data;      // interleaved
    float at(int frame, int ch) const { return frame < frames ? data[size_t(frame * channels + (channels > 1 ? ch : 0))] / 32768.f : 0.f; }
};
using Zones = std::vector<Zone>;

static std::array<std::atomic<const Zones*>, kInstrumentCount> s_zones {};

static void loadInstrument(int index) {
    static std::mutex mutex;
    static std::map<int, std::unique_ptr<Zones>> storage;
    std::lock_guard g(mutex);
    if (s_zones[size_t(index)].load()) return;
    auto zones = std::make_unique<Zones>();
    const auto dir = kit::resourceDir() / kInstruments[index];
    std::ifstream list(dir / "zones.txt");
    list.imbue(std::locale::classic());
    std::string line;
    while (std::getline(list, line)) {
        std::istringstream in(line);
        in.imbue(std::locale::classic());
        Zone z;
        std::string file;
        if (!(in >> file >> z.key >> z.tune >> z.loopStart >> z.loopEnd >> z.gain)) continue;
        std::ifstream f(dir / file, std::ios::binary);
        const std::vector<char> bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        short* pcm = nullptr;
        int rate = 0;
        z.frames = stb_vorbis_decode_memory(reinterpret_cast<const unsigned char*>(bytes.data()), int(bytes.size()), &z.channels, &rate, &pcm);
        if (z.frames <= 0) continue;
        z.rate = rate;
        z.loopEnd = std::min(z.loopEnd, z.frames - 1);
        z.data.assign(pcm, pcm + size_t(z.frames) * size_t(z.channels));
        std::free(pcm);
        zones->push_back(std::move(z));
    }
    s_zones[size_t(index)].store(zones.get());
    storage[index] = std::move(zones);
}

class AcousticInstrument : public kit::InstrumentProcessor {
    struct Voice {
        const Zone* zone = nullptr;
        bool held = false;
        int tag = 0;
        double pos = 0, step = 1;
        float gain = 1, pan = 0;
        Adsr env;
        Svf filter[2];
        float left = 1, right = 1;      // the pan of the note itself
        unsigned age = 0;
    };
    std::array<Voice, 48> m_voices;
    unsigned m_age = 0;
    double m_wow = 0;
    // Loads recordings outside the audio thread
    std::thread m_loader;
    std::atomic<bool> m_loading { false };
    bool m_first = true;

    const Zones* zones() {
        const int index = std::clamp(int(m_p[AcoP::Instrument]), 0, kInstrumentCount - 1);
        const Zones* z = s_zones[size_t(index)].load();
        if (z) return z;
        if (m_first || (m_ctx && m_ctx->offline)) {
            // First block after loading the plugin: hosts run it before playback matters. An export waits too
            loadInstrument(index);
        } else if (!m_loading.exchange(true)) {
            if (m_loader.joinable()) m_loader.join();
            m_loader = std::thread([this, index] { loadInstrument(index); m_loading = false; });
        }
        return s_zones[size_t(index)].load();
    }
    void startVoice(const Zones& zones, float key, const kit::NoteEvent& e, float level) {
        using namespace AcoP;
        const Zone* best = nullptr;
        for (const Zone& z : zones) if (!best || std::abs(float(z.key) - key) < std::abs(float(best->key) - key)) best = &z;
        if (!best) return;
        Voice* v = nullptr;
        for (auto& c : m_voices) if (!c.zone) { v = &c; break; }
        if (!v) { v = &m_voices[0]; for (auto& c : m_voices) if (c.age < v->age) v = &c; }
        v->zone = best;
        v->held = true;
        v->tag = e.voiceTag;
        v->pos = 0;
        v->step = std::pow(2.0, (key - best->key - best->tune / 100.0) / 12.0) * best->rate / m_sr;
        const float dynamics = m_p[Dynamics];
        v->gain = best->gain * level * (1.f - dynamics + dynamics * e.velocity * e.velocity * 1.4f);
        // low notes on the left, high notes on the right, like in front of the instrument
        v->pan = best->channels == 1 ? std::clamp((key - 60.f) / 48.f, -0.6f, 0.6f) : 0.f;
        panGains(e.pan, v->left, v->right);
        // soft notes are darker
        const float cutoff = m_p[Tone] * std::pow(2.f, -2.5f * dynamics * (1.f - e.velocity));
        for (auto& f : v->filter) { f.reset(); f.set(m_sr, cutoff, 0.05f); }
        v->env.kill();
        v->env.setup(m_sr, m_p[Attack], m_p[Length], m_p[Length] >= 9.9f ? 1.f : 0.f, m_p[Release]);
        v->env.gate(true);
        v->age = ++m_age;
    }

public:
    ~AcousticInstrument() override { if (m_loader.joinable()) m_loader.join(); }
    void reset() override { for (auto& v : m_voices) v = {}; m_age = 0; m_wow = 0; }

protected:
    void noteOn(const kit::NoteEvent& e) override {
        using namespace AcoP;
        const Zones* z = zones();
        if (!z) return;
        const float key = e.pitch() + m_p[Octave] * 12.f;
        startVoice(*z, key, e, 1.f);
        if (m_p[Layer] > 0.01f) startVoice(*z, key + 12.f, e, m_p[Layer]);
    }
    void noteOff(const kit::NoteEvent& e) override {
        for (auto& v : m_voices) if (v.zone && v.held && v.tag == e.voiceTag) { v.held = false; v.env.gate(false); }
    }
    void render(float* L, float* R, int n) override {
        using namespace AcoP;
        zones(); // a new choice of instrument starts loading before the first note
        m_first = false;
        const float volume = m_p[Volume] * m_p[Volume] * 1.1f;
        const float width = m_p[Width] * 2.f;
        const double depth = double(m_p[Wow]) * m_p[Wow] * 0.02; // up to about a third of a semitone
        const double bent = std::pow(2.0, bend() / 12.0);
        const double wowStep = double(m_p[WowRate]) / m_sr;
        for (auto& v : m_voices) {
            if (!v.zone) continue;
            const Zone& z = *v.zone;
            const bool looped = z.loopEnd > z.loopStart;
            const float gl = v.left * v.gain * volume * (1.f - std::max(0.f, v.pan * width * 0.5f)), gr = v.right * v.gain * volume * (1.f + std::min(0.f, v.pan * width * 0.5f));
            for (int i = 0; i < n; ++i) {
                const float env = v.env.next();
                const int f = int(v.pos);
                if (!v.env.active() || f >= z.frames - 2) { v.zone = nullptr; v.env.kill(); break; }
                const float t = float(v.pos - f);
                float s[2];
                for (int c = 0; c < std::min(2, z.channels); ++c) {
                    // 4-point Hermite interpolation
                    const float a = z.at(std::max(0, f - 1), c), b = z.at(f, c), d = z.at(f + 1, c), e = z.at(f + 2, c);
                    const float c1 = 0.5f * (d - a), c2 = a - 2.5f * b + 2.f * d - 0.5f * e, c3 = 0.5f * (e - a) + 1.5f * (b - d);
                    s[c] = v.filter[c].process(((c3 * t + c2) * t + c1) * t + b);
                }
                if (z.channels == 1) s[1] = s[0];
                const float mid = 0.5f * (s[0] + s[1]), side = 0.5f * (s[0] - s[1]) * width;
                L[i] += (mid + side) * env * gl;
                R[i] += (mid - side) * env * gr;
                double step = v.step * bent;
                if (depth > 0) step *= 1.0 + depth * fastSine(float(m_wow + i * wowStep));
                v.pos += step;
                if (looped && v.pos >= z.loopEnd) v.pos -= z.loopEnd - z.loopStart;
            }
        }
        m_wow = std::fmod(m_wow + n * wowStep, 1.0);
    }
};

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar Acoustic", "Instrument|Sampler", { 0x6DBF5F10, 0x193E2F80, 0x40FE2962, 0x7866E84B }, true, false, "",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::plugins::table(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::plugins::AcousticInstrument()); } } })
