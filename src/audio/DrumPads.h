#pragma once
// Plays the drum pads (core/Pads.h): sixteen one-shot sounds with their own settings
#include "Instruments.h"
#include "core/Pads.h"

namespace halfstar {

class DrumPadsInstrument : public Instrument {
public:
    DrumPadsInstrument() { m_last.fill(-1); }
    void setSound(int pad, int which, SamplePtr s) { m_sounds[size_t(pad)][size_t(which)] = std::move(s); }
    // Where a pad is heard instead of its track, for the next block
    struct Place { float* l = nullptr; float* r = nullptr; };
    using Places = std::array<Place, pads::COUNT>;
    void setPlaces(const Places& places) { m_places = places; }
    void allNotesOff() override;
    bool isSilent() const override;

protected:
    void begin(const Track& ch) override { m_done = 0; m_p = ch.params.size() >= size_t(pads::COUNT * PadP::Count) ? ch.params.data() : nullptr; }
    void noteOn(const NoteEvent& e, const Track& ch) override;
    void noteOff(const NoteEvent&) override {}      // a drum rings out
    void render(float* L, float* R, int n) override;

private:
    void strike(int pad, const SamplePtr& sound, const NoteEvent& e);
    struct Voice {
        bool active = false, choked = false;
        int pad = 0;
        unsigned age = 0;
        SamplePtr sound;
        double pos = 0, step = 1;
        float velocity = 1, env = 1, fall = 1, fade = 1;
        float left = 1, right = 1;      // the pan of the note
        dsp::Svf filter[2];
    };
    std::array<std::array<SamplePtr, pads::MOST>, pads::COUNT> m_sounds;
    std::array<int, pads::COUNT> m_last;    // which one was played last, -1: none yet
    static constexpr unsigned SEED = 0x2545f491;
    unsigned m_chance = SEED;
    std::array<Voice, 48> m_voices;
    const float* m_p = nullptr;
    unsigned m_age = 0;
    Places m_places;
    int m_done = 0;             // samples of this block
};

} // namespace halfstar
