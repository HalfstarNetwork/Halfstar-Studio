#pragma once
// Halfstar Plugin Kit — the DSP side of a plugin.
//
// A plugin implements Processor (effects) or InstrumentProcessor (instruments).
// The kit turns it into a VST3 plugin: parameters, state, buses and events are
// handled for you. Processors never allocate in process().
#include <algorithm>
#include <array>
#include <vector>

namespace halfstar::kit {

struct NoteEvent {
    int offset = 0;       // sample position inside the block
    bool on = true;
    int key = 60;
    float velocity = 0.8f;
    bool slide = false;   // glide into this note (sent on MIDI channel 2)
    int voiceTag = 0;     // matches note-on and note-off
    float tune = 0.f;     // semitones to add to the key, in songs that have another tuning: see pitchOf()
};

struct ProcessContext {
    float sampleRate = 48000.f;
    double bpm = 120.0;
    double ppqPosition = 0.0;
    bool playing = false;
    bool offline = false;         // an export: take the time it needs, the result must be the same each time
    float bend = 0.f;             // instruments: semitones added to every note, now (pitch wheel)
    const float* sideL = nullptr; // sidechain input, when connected
    const float* sideR = nullptr;
};

// A sound chosen by the user, decoded. samples 0: none
struct Sound {
    const float* left = nullptr;
    const float* right = nullptr;       // the same as left when it is mono
    int samples = 0;
    float sampleRate = 48000.f;
};

class Processor {
public:
    virtual ~Processor() = default;
    virtual void prepare(float sampleRate) = 0;
    virtual void reset() {}
    // L/R hold the input (effects) or silence (instruments) and receive the output.
    virtual void process(float* L, float* R, int n, const float* params, const ProcessContext& ctx,
                         const NoteEvent* events, int eventCount) = 0;
    // The sound given to a plugin whose descriptor has a "File". Never on the audio thread, but
    // process() may run meanwhile. Copy what is needed: it is gone after the call
    virtual void setSound(const Sound& sound) { (void)sound; }
    // Optional meter shown by hosts as a read-only parameter (e.g. gain reduction in dB)
    virtual float meter() const { return 0.f; }
    // Samples between the input and the output (look-ahead). Hosts delay the other tracks as much,
    // so that everything stays in time. Constant after prepare().
    virtual int latency() const { return 0; }
};

// Instruments: the kit splits the block at each event and calls noteOn/noteOff/render.
class InstrumentProcessor : public Processor {
public:
    void prepare(float sampleRate) override { m_sr = sampleRate; reset(); }
    void process(float* L, float* R, int n, const float* params, const ProcessContext& ctx,
                 const NoteEvent* events, int eventCount) final {
        m_p = params;
        m_ctx = &ctx;
        int pos = 0;
        for (int i = 0; i < eventCount; ++i) {
            const NoteEvent& e = events[i];
            const int off = std::clamp(e.offset, 0, n);
            if (off > pos) { render(L + pos, R + pos, off - pos); pos = off; }
            if (e.on) { m_tunes[size_t(e.key & 127)] = e.tune; noteOn(e); } else noteOff(e);
        }
        if (pos < n) render(L + pos, R + pos, n - pos);
    }

protected:
    // How high a key sounds, in semitones, with the tuning of the song. Use it instead of the key when a pitch is computed
    float pitchOf(int key) const { return float(key) + m_tunes[size_t(key & 127)]; }
    // Add it to the key when a pitch is computed; at least at each render()
    float bend() const { return m_ctx ? m_ctx->bend : 0.f; }
    virtual void noteOn(const NoteEvent& e) = 0;
    virtual void noteOff(const NoteEvent& e) = 0;
    virtual void render(float* L, float* R, int n) = 0; // adds into L/R
    float m_sr = 48000.f;
    const float* m_p = nullptr;
    const ProcessContext* m_ctx = nullptr;

private:
    std::array<float, 128> m_tunes {};      // of the last note of each key
};

} // namespace halfstar::kit
