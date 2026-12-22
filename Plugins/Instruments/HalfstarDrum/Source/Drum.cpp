// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Drum — VST3 plugin built with the Halfstar Plugin Kit.
//
// One drum at a time. Every model is made of the same parts, a body that sounds a note, a noise and
// a click, so that the same knobs work on all of them. The middle of a knob is the natural sound.
#include "halfstar/kit/Dsp.h"
#include "halfstar/kit/Vst3Plugin.h"

#include <array>

namespace halfstar::plugins {

using namespace halfstar::dsp;

namespace DrumP { enum { Model, Tune, Keys, Punch, Drop, Decay, Colour, Noise, Tone, Click, Drive, LowCut, Cutoff, Width, Variation, Volume, Count }; }
enum Drum { Kick, Snare, Clap, ClosedHat, OpenHat, Cymbal, Tom, Rim, Cowbell, Shaker, DrumCount };

static const kit::ParamTable& table() {
    using namespace kit;
    static const ParamTable t = {
        C("Drum", { "Kick", "Snare", "Clap", "Closed hi-hat", "Open hi-hat", "Cymbal", "Tom", "Rim shot", "Cowbell", "Shaker" }, 0, "Drum"),
        P("Tune", -24, 24, 0, Kind::Linear, "st", "Drum"),
        B("Follow the keys", false, "Drum"),
        P("Punch", 0, 1, 0.5f, Kind::Linear, "%", "Body"),
        P("Drop time", 0.005f, 0.3f, 0.035f, Kind::Log, "s", "Body"),
        P("Length", 0.1f, 10, 1, Kind::Log, "x", "Body"),
        P("Colour", 0, 1, 0.5f, Kind::Linear, "%", "Body"),
        P("Noise", 0, 1, 0.5f, Kind::Linear, "%", "Noise"),
        P("Brightness", 0, 1, 0.5f, Kind::Linear, "%", "Noise"),
        P("Click", 0, 1, 0.5f, Kind::Linear, "%", "Noise"),
        P("Drive", 0, 1, 0, Kind::Linear, "%", "Output"),
        P("Low cut", 10, 2000, 10, Kind::Log, "Hz", "Output"),
        P("Cutoff", 200, 20000, 20000, Kind::Log, "Hz", "Output"),
        P("Width", 0, 1, 0.3f, Kind::Linear, "%", "Output"),
        P("Variation", 0, 1, 0, Kind::Linear, "%", "Output"),
        P("Volume", 0, 1, 0.8f, Kind::Linear, "%", "Output"),
    };
    return t;
}

// What makes each drum itself. Times are in seconds, to -60 dB
struct Shape {
    float key;                  // of the body, as a MIDI key
    float body, bodyTime;
    float sweep;                // how many times higher the body starts, at full punch
    float noise, noiseTime;
    float noiseLow, noiseHigh;  // Hz
    float click;
    float level;
};
static constexpr std::array<Shape, DrumCount> shapes { {
    //  key   body  time   sweep noise time   low    high    click level
    {  31.f, 1.00f, 0.65f, 7.f, 0.05f, 0.06f,  300.f,  3000.f, 0.35f, 0.95f },    // Kick
    {  54.f, 0.60f, 0.22f, 1.6f, 0.75f, 0.26f, 1100.f,  8500.f, 0.30f, 1.10f },   // Snare
    {  60.f, 0.00f, 0.10f, 0.f, 1.60f, 0.34f,  750.f,  2600.f, 0.00f, 1.90f },    // Clap
    {  60.f, 0.55f, 0.09f, 0.f, 0.45f, 0.08f, 7000.f, 16000.f, 0.15f, 2.10f },    // Closed hi-hat
    {  60.f, 0.55f, 0.62f, 0.f, 0.45f, 0.55f, 7000.f, 16000.f, 0.12f, 1.60f },    // Open hi-hat
    {  60.f, 0.60f, 2.60f, 0.f, 0.55f, 2.20f, 3600.f, 15000.f, 0.15f, 1.30f },    // Cymbal
    {  45.f, 1.00f, 0.55f, 1.2f, 0.06f, 0.12f,  400.f,  3000.f, 0.25f, 0.95f },   // Tom
    {  79.f, 0.90f, 0.045f, 0.4f, 0.25f, 0.03f, 1500.f,  9000.f, 0.50f, 0.85f },  // Rim shot
    {  73.f, 0.90f, 0.50f, 0.f, 0.00f, 0.05f, 1000.f,  5000.f, 0.20f, 0.70f },    // Cowbell
    {  60.f, 0.00f, 0.10f, 0.f, 1.10f, 0.13f, 5200.f, 14000.f, 0.00f, 3.60f },    // Shaker
} };

// One hit, from its first sample to silence
class Hit {
public:
    bool active() const { return m_active; }
    int drum() const { return m_drum; }
    void stop() { m_active = false; }
    void choke() { m_choked = true; }

    void start(const float* p, float sampleRate, int key, float velocity, Rng& chance, float tune = 0, float pan = 0) {
        using namespace DrumP;
        *this = {};
        m_active = true;
        m_sr = sampleRate;
        m_drum = std::clamp(int(p[Model]), 0, int(DrumCount) - 1);
        m_shape = shapes[size_t(m_drum)];
        const float vary = p[Variation];
        const auto about = [&](float amount) { return 1.f + chance.next() * amount * vary; };
        // In key: middle C gives the C that is the closest to the natural pitch
        m_key = (p[Keys] >= 0.5f ? std::round(m_shape.key / 12.f) * 12.f + float(key - 60) : m_shape.key) + p[Tune] + tune + chance.next() * 0.6f * vary;
        const float length = p[Decay] * about(0.25f);
        m_bodyFall = fall(m_shape.bodyTime * length);
        m_noiseFall = fall(m_shape.noiseTime * length);
        // Twice the middle at the end of the knob
        m_bodyLevel = m_shape.body;
        m_noiseLevel = m_shape.noise * p[Noise] * 2.f * about(0.2f);
        if (m_shape.body == 0) m_noiseLevel = m_shape.noise * (0.5f + p[Noise]);      // nothing else to hear
        m_clickLevel = m_shape.click * p[Click] * 2.f * (0.4f + 0.6f * velocity) * about(0.3f);
        m_sweep = m_shape.sweep * p[Punch] * 2.f * (0.7f + 0.3f * velocity);
        m_sweepFall = std::exp(-1.f / std::max(1.f, p[Drop] * 0.45f * m_sr));
        m_colour = p[Colour];
        const float bright = std::exp2((p[Tone] - 0.5f) * 3.f) * (0.85f + 0.15f * velocity) * about(0.12f);
        for (int c = 0; c < 2; ++c) {
            m_low[c].set(m_sr, m_shape.noiseLow * std::sqrt(bright), 0.1f);
            m_high[c].set(m_sr, std::min(m_shape.noiseHigh * bright, 19000.f), 0.1f);
            m_metal[c].set(m_sr, std::min(m_shape.noiseLow * bright, 15000.f), 0.35f);
            m_random[c].s = 0x12345678u + uint32_t(int((chance.next() + 1.f) * 1e6f)) * 2654435761u * (vary > 0 ? 1u : 0u) + uint32_t(c) * 977u;
        }
        m_clickFilter.set(m_sr, std::min(2200.f * bright, 15000.f), 0.2f);
        m_clickFall = fall(0.012f);
        m_width = p[Width];
        panGains(pan, m_left, m_right);
        m_gain = m_shape.level * std::pow(std::max(velocity, 0.f), 1.4f) * about(0.12f);
    }

    // Adds a sample to l and r
    void next(float bend, float& l, float& r) {
        const float t = float(m_age) / m_sr;
        const float hz = midiToHz(m_key + bend) * (1.f + m_sweep * m_sweepNow);
        m_sweepNow *= m_sweepFall;
        float body = 0, side = 0;
        if (m_bodyLevel > 0 && m_bodyNow > 1e-5f) {
            body = this->body(hz) * m_bodyLevel * m_bodyNow;
            m_bodyNow *= m_bodyFall;
        }
        if (m_noiseLevel > 0 && m_noiseNow > 1e-5f) {
            const float middle = m_random[0].next(), other = m_random[1].next(), amount = m_noiseLevel * noiseShape(t);
            const float a = noise(0, middle), b = m_width > 0 ? noise(1, other) : 0.f;
            body += a * amount;
            side = b * amount * m_width;
            m_noiseNow *= m_noiseFall;
        }
        if (m_clickLevel > 0 && m_clickNow > 1e-4f) {
            body += m_clickFilter.process(m_random[0].next(), 1) * m_clickLevel * m_clickNow;
            m_clickNow *= m_clickFall;
        }
        // Half a millisecond to begin: a drum, not a scratch
        const float in = std::min(1.f, float(m_age + 1) / (0.0004f * m_sr));
        if (m_choked && (m_fade -= 1.f / (0.004f * m_sr)) <= 0) { m_active = false; return; }
        const float g = m_gain * in * m_fade;
        l += (body + side) * g * m_left;
        r += (body - side) * g * m_right;
        ++m_age;
        if ((m_bodyLevel <= 0 || m_bodyNow <= 1e-5f) && (m_noiseLevel <= 0 || m_noiseNow <= 1e-5f) && t > 0.06f) m_active = false;
    }

private:
    float fall(float seconds) const { return std::exp(-6.9f / std::max(8.f, seconds * m_sr)); }

    float turn(int i, float hz) { m_phase[size_t(i)] += hz / m_sr; m_phase[size_t(i)] -= std::floor(m_phase[size_t(i)]); return m_phase[size_t(i)]; }
    // A square whose edges are rounded, so that it does not whistle
    float square(int i, float hz) {
        const double dt = double(hz) / m_sr, at = double(turn(i, hz)), half = at < 0.5 ? at + 0.5 : at - 0.5;
        return (at < 0.5 ? 1.f : -1.f) + Osc::blep(at, dt) - Osc::blep(half, dt);
    }

    float body(float hz) {
        switch (m_drum) {
        case Kick: case Tom: {
            // From a pure note to one with harmonics
            const float x = fastSine(turn(0, hz)), push = 0.4f + m_colour * m_colour * 5.f;
            return std::tanh(x * push) / std::tanh(push);
        }
        case Snare:             // two modes of the skin: apart, it rings like metal
            return 0.65f * fastSine(turn(0, hz)) + 0.45f * fastSine(turn(1, hz * (1.3f + 0.9f * m_colour)));
        case Rim:
            return 0.6f * fastSine(turn(0, hz)) + 0.5f * fastSine(turn(1, hz * (1.8f + 1.6f * m_colour)));
        case Cowbell: {
            const float x = 0.5f * (square(0, hz) + square(1, hz * (1.36f + 0.24f * m_colour)));
            return m_metal[0].process(x, 2) * (0.6f + 0.9f * m_bodyNow);
        }
        default: {              // six squares that do not agree, as in the first drum machines
            static constexpr float ratio[] = { 1.f, 1.4826f, 1.8003f, 2.5460f, 2.6303f, 3.8967f };
            const float base = hz * 1.18f;
            float x = 0;
            for (int i = 0; i < 6; ++i) x += square(i, base * (1.f + (ratio[i] - 1.f) * (0.55f + 0.9f * m_colour)));
            return m_metal[1].process(m_metal[0].process(x * 0.5f, 1), 1);
        }
        }
    }

    float noise(int c, float x) { return m_high[c].process(m_low[c].process(x, 1), 0) * m_noiseNow; }

    float noiseShape(float t) const {
        if (m_drum == Clap) {   // several hands, a moment apart, then the room
            const float gap = 0.006f + 0.010f * m_colour;
            const int hand = int(t / gap);
            return hand < 3 ? std::exp(-(t - float(hand) * gap) * 260.f) : 0.9f;
        }
        if (m_drum == Shaker) return std::min(1.f, t / (0.006f + 0.05f * m_colour));    // the grains take time to land
        return 1.f;
    }

    bool m_active = false, m_choked = false;
    int m_drum = 0, m_age = 0;
    float m_sr = 48000, m_key = 36;
    Shape m_shape = shapes[0];
    float m_bodyLevel = 0, m_noiseLevel = 0, m_clickLevel = 0, m_sweep = 0, m_colour = 0.5f, m_width = 0, m_gain = 1, m_fade = 1, m_left = 1, m_right = 1;
    float m_bodyNow = 1, m_noiseNow = 1, m_clickNow = 1, m_sweepNow = 1;
    float m_bodyFall = 0, m_noiseFall = 0, m_clickFall = 0, m_sweepFall = 0;
    std::array<float, 6> m_phase {};
    Svf m_low[2], m_high[2], m_metal[2], m_clickFilter;
    Rng m_random[2];
};

// What comes after the drum itself
struct Output {
    Svf low[2], high[2];
    void process(const float* p, float sr, float* l, float* r, int n) {
        using namespace DrumP;
        const bool lowCut = p[LowCut] > 11.f, cutoff = p[Cutoff] < 19900.f;
        for (int c = 0; c < 2; ++c) { low[c].set(sr, p[LowCut], 0.15f); high[c].set(sr, p[Cutoff], 0.15f); }
        // The loudest places keep their level, the others come up to them
        const float drive = 1.f + p[Drive] * p[Drive] * 24.f, down = 0.8f / std::tanh(0.8f * drive), volume = p[Volume] * p[Volume];
        for (int c = 0; c < 2; ++c) {
            float* x = c ? r : l;
            for (int i = 0; i < n; ++i) {
                float v = x[i];
                if (p[Drive] > 0) v = std::tanh(v * drive) * down;
                if (lowCut) v = low[c].process(v, 1);
                if (cutoff) v = high[c].process(v, 0);
                x[i] = v * volume;
            }
        }
    }
};

class DrumInstrument : public kit::InstrumentProcessor {
    std::array<Hit, 8> m_hits;
    Rng m_chance;
    Output m_output;
    unsigned m_next = 0;

public:
    void reset() override {
        for (Hit& h : m_hits) h.stop();
        m_next = 0;
        m_chance = {};
        m_output = {};
    }

protected:
    void noteOn(const kit::NoteEvent& e) override {
        // A drum that is hit again starts again; the hits of a cymbal pile up
        const bool cuts = int(m_p[DrumP::Model]) != Cymbal;
        if (cuts) for (Hit& h : m_hits) if (h.active()) h.choke();
        const auto free = std::find_if(m_hits.begin(), m_hits.end(), [](const Hit& h) { return !h.active(); });
        Hit& h = free != m_hits.end() ? *free : m_hits[size_t(m_next++) % m_hits.size()];
        h.start(m_p, m_sr, e.key, e.velocity, m_chance, e.tune, e.pan);
    }
    void noteOff(const kit::NoteEvent&) override {}     // a drum rings out
    void render(float* L, float* R, int n) override {
        for (Hit& h : m_hits) for (int i = 0; i < n && h.active(); ++i) h.next(bend(), L[i], R[i]);
        m_output.process(m_p, m_sr, L, R, n);
    }
};

// The hit as it will be heard, from its start to where it has died away
static bool picture(int which, const float* p, const kit::Sound&, float* out, int n) {
    if (which != 0 || n < 4) return false;
    constexpr float sr = 24000;
    constexpr int most = int(sr) * 4;
    std::vector<float> l(size_t(most), 0.f), r(size_t(most), 0.f);
    Hit h;
    Rng chance;
    h.start(p, sr, 60, 1.f, chance);
    for (int i = 0; i < most && h.active(); ++i) h.next(0, l[size_t(i)], r[size_t(i)]);
    Output().process(p, sr, l.data(), r.data(), most);
    float peak = 1e-6f;
    for (const float v : l) peak = std::max(peak, std::abs(v));
    int end = most;
    while (end > int(sr * 0.05f) && std::abs(l[size_t(end - 1)]) < peak * 0.02f) --end;
    // The highest and the lowest places of each part, one after the other
    for (int i = 0; i < n; ++i) {
        const int from = int(int64_t(i) * end / n), to = std::max(from + 1, int(int64_t(i + 1) * end / n));
        float high = 0, low = 0;
        for (int k = from; k < to; ++k) { high = std::max(high, l[size_t(k)]); low = std::min(low, l[size_t(k)]); }
        float v = i % 2 ? high : low;
        // A slow wave only goes one way in such a short time: its top is not lost
        if (const float other = i % 2 ? low : high; std::abs(v) < std::abs(other) * 0.3f) v = other;
        out[i] = to - from < 3 ? l[size_t(from)] / peak : v / peak;
    }
    out[0] = out[n - 1] = 0;
    return true;
}

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar Drum", "Instrument|Drum", { 0x3E9A5C71, 0xD42B4806, 0x91F7A3BE, 0x5C60E82D }, true, false, "",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::plugins::table(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::plugins::DrumInstrument()); },
    halfstar::plugins::picture } })
