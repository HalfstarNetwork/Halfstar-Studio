#pragma once
// Plays a preset of a SoundFont or of an SFZ file (audio/SoundBank.h)
#include "Instruments.h"
#include "SoundBank.h"

namespace halfstar {

class SoundBankInstrument : public Instrument {
public:
    // Returns the previous preset: it may be large, so it is given back outside of the lock
    soundbank::PresetPtr setPreset(soundbank::PresetPtr p);
    void allNotesOff() override;
    bool isSilent() const override;

protected:
    void begin(const Track& ch) override;
    void noteOn(const NoteEvent& e, const Track& ch) override;
    void noteOff(const NoteEvent& e) override;
    void render(float* L, float* R, int n) override;

private:
    static constexpr int VOICES = 128;
    static constexpr int CONTROL = 32;  // samples between two looks at what moves slowly
    // Delay, attack, hold, decay down to the sustain, release. The volume falls by the same number of
    // decibels every second, the filter in a straight line
    struct Shape {
        enum Stage { Delay, Attack, Hold, Decay, Sustain, Release, Over };
        Stage stage = Delay;
        float value = 0, sustain = 1, attack = 1, decay = 0, release = 0;
        int wait = 0, hold = 0;
        bool exponential = true;
        void start(const soundbank::Envelope& e, float sampleRate, bool isVolume, float holdScale, float decayScale);
        void letGo() { if (stage != Over) stage = Release; }
        float next();
    };
    struct Voice {
        bool active = false, released = false, choked = false;
        int tag = 0;
        unsigned note = 0;              // zones started by the same key do not cut each other
        const soundbank::Zone* zone = nullptr;
        double pos = 0, step = 1;
        int age = 0;                    // samples since it began
        float gainL = 0, gainR = 0, fade = 1;
        float cutoff = 0, resonance = 0;
        Shape volume, modulation;
        dsp::Svf filter[2];
    };
    std::array<Voice, VOICES> m_voices;
    soundbank::PresetPtr m_preset;
    std::vector<unsigned short> m_turns;    // notes each zone was asked for: some play one time out of three
    const float* m_p = nullptr;
    unsigned m_note = 0;
    dsp::Rng m_chance;
    void renderVoice(Voice& v, float* L, float* R, int n);
};

} // namespace halfstar
