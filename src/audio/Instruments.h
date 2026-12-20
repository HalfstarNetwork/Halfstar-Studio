#pragma once
// Instruments intégrés : Sampler (avec découpage), 808, Synthé.
#include "Sample.h"
#include "core/Project.h"
#include "dsp/Dsp.h"
#include <array>
#include <memory>
#include <vector>

namespace halfstar {

struct NoteEvent {
    int offset = 0;     // position dans le bloc (en échantillons)
    bool on = true;
    int key = 60;
    float velocity = 0.8f;
    bool slide = false;
    int voiceTag = 0;   // identifie la note (pour faire correspondre on/off)
};

class Instrument {
public:
    virtual ~Instrument() = default;
    virtual void prepare(float sampleRate) { m_sr = sampleRate; }
    // Ajoute (+=) le rendu dans L/R. Les événements sont triés par offset.
    void process(float* L, float* R, int n, const std::vector<NoteEvent>& events, const Channel& ch);
    virtual void allNotesOff() = 0;
    virtual bool isSilent() const = 0;

protected:
    virtual void begin(const Channel& ch) { (void)ch; }
    virtual void noteOn(const NoteEvent& e, const Channel& ch) = 0;
    virtual void noteOff(const NoteEvent& e) = 0;
    virtual void render(float* L, float* R, int n) = 0;
    float m_sr = 48000.f;
};

// ---------------------------------------------------------------------------
class SamplerInstrument : public Instrument {
public:
    void setSample(SamplePtr s) { m_pending = std::move(s); }
    void allNotesOff() override;
    bool isSilent() const override;
protected:
    void begin(const Channel& ch) override;
    void noteOn(const NoteEvent& e, const Channel& ch) override;
    void noteOff(const NoteEvent& e) override;
    void render(float* L, float* R, int n) override;
private:
    struct Voice {
        bool active = false;
        int tag = 0;
        double pos = 0, inc = 1, end = 0, startPos = 0;
        bool reverse = false;
        float gain = 1, fade = 1;
        bool fadingOut = false;
        dsp::Adsr env;
        dsp::Svf filt[2];
        SamplePtr sample;
    };
    std::array<Voice, 32> m_voices;
    SamplePtr m_sample, m_pending;
    const float* m_p = nullptr;
    std::vector<float> m_slices;
    bool m_oneShot = true;
};

// ---------------------------------------------------------------------------
class Bass808Instrument : public Instrument {
public:
    void allNotesOff() override { m_env.kill(); m_held.clear(); }
    bool isSilent() const override { return !m_env.active(); }
protected:
    void begin(const Channel& ch) override { m_p = ch.params.data(); }
    void noteOn(const NoteEvent& e, const Channel& ch) override;
    void noteOff(const NoteEvent& e) override;
    void render(float* L, float* R, int n) override;
private:
    const float* m_p = nullptr;
    dsp::Adsr m_env;
    double m_phase = 0;
    float m_curKey = 36, m_targetKey = 36, m_glideFrom = 36;
    float m_glidePos = 1, m_glideInc = 1;
    float m_punchT = 1, m_vel = 1, m_clickT = 1;
    dsp::Svf m_lp;
    dsp::Rng m_rng;
    std::vector<std::pair<int, int>> m_held; // (tag, key)
};

// ---------------------------------------------------------------------------
class SynthInstrument : public Instrument {
public:
    void allNotesOff() override;
    bool isSilent() const override;
protected:
    void begin(const Channel& ch) override;
    void noteOn(const NoteEvent& e, const Channel& ch) override;
    void noteOff(const NoteEvent& e) override;
    void render(float* L, float* R, int n) override;
private:
    static constexpr int MAX_UNI = 7;
    struct Voice {
        bool active = false;
        int tag = 0, key = 60;
        float vel = 1, curKey = 60, targetKey = 60;
        dsp::Osc osc1[MAX_UNI], osc2[MAX_UNI];
        float tri1[MAX_UNI] {}, tri2[MAX_UNI] {};
        dsp::Osc sub;
        float subTri = 0;
        dsp::Adsr amp, fenv;
        dsp::Svf filt[2];
        unsigned age = 0;
    };
    std::array<Voice, 16> m_voices;
    const float* m_p = nullptr;
    dsp::Rng m_rng;
    unsigned m_counter = 0;
    std::vector<std::pair<int, int>> m_monoHeld;
    void setupEnvs(Voice& v);
};

std::unique_ptr<Instrument> createInstrument(InstrumentType t);

} // namespace halfstar
