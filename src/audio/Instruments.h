#pragma once
// Built-in instruments: Sampler (with slicing), 808, Synth.
#include "Sample.h"
#include "core/Project.h"
#include "halfstar/kit/Dsp.h"
#include <array>
#include <cmath>
#include <memory>
#include <vector>

namespace halfstar {

struct NoteEvent {
    int offset = 0;     // position inside the block (samples)
    bool on = true;
    int key = 60;
    float velocity = 0.8f;
    bool slide = false;
    int voiceTag = 0;   // identifies the note (to match on/off)
};

class Instrument {
public:
    virtual ~Instrument() = default;
    virtual void prepare(float sampleRate) { m_sr = sampleRate; }
    // Adds (+=) its output to L/R. Events are sorted by offset.
    void process(float* L, float* R, int n, const std::vector<NoteEvent>& events, const Track& ch);
    void setBend(float semitones) { m_bend = semitones == 0.f ? 1.0 : std::pow(2.0, semitones / 12.0); }
    virtual void allNotesOff() = 0;
    virtual bool isSilent() const = 0;

protected:
    virtual void begin(const Track& ch) { (void)ch; }
    virtual void noteOn(const NoteEvent& e, const Track& ch) = 0;
    virtual void noteOff(const NoteEvent& e) = 0;
    virtual void render(float* L, float* R, int n) = 0;
    float m_sr = 48000.f;
    double m_bend = 1;      // speed of the sounds that are playing (pitch bend)
};

// ---------------------------------------------------------------------------
class SamplerInstrument : public Instrument {
public:
    void setSample(SamplePtr s) { m_pending = std::move(s); }
    void allNotesOff() override;
    bool isSilent() const override;
protected:
    void begin(const Track& ch) override;
    void noteOn(const NoteEvent& e, const Track& ch) override;
    void noteOff(const NoteEvent& e) override;
    void render(float* L, float* R, int n) override;
private:
    struct Voice {
        bool active = false;
        int tag = 0;
        double pos = 0, inc = 1, end = 0, startPos = 0;
        double dir = 1;             // 1 forward, -1 backward
        int loop = 0;               // SamplerP::Loop
        double loopStart = 0, crossfade = 0;    // frames; the loop ends at `end`
        bool softEdge = false;      // stops inside the sound: a very short fade avoids a click
        float gain = 1, fade = 1;
        bool fadingOut = false;
        dsp::Adsr env;
        dsp::Svf filt[2];
        SamplePtr sample;
    };
    static bool advance(Voice& v, double bend);  // to the next frame; false when the sound is over
    std::array<Voice, 32> m_voices;
    SamplePtr m_sample, m_pending;
    const float* m_p = nullptr;
    std::vector<float> m_slices;
    bool m_oneShot = true;
};

// ---------------------------------------------------------------------------

// ---------------------------------------------------------------------------

std::unique_ptr<Instrument> createInstrument(InstrumentType t);

} // namespace halfstar
