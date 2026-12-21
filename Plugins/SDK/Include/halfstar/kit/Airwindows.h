#pragma once
// Halfstar Plugin Kit — runs an Airwindows effect class (Plugins/SDK/ThirdParty/airwindows)
// as a kit::Processor. `map` turns our parameter values into the effect's own (all 0..1).
#include "Processor.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>

namespace halfstar::kit {

template <class Effect, int ParamCount>
class AirwindowsProcessor : public Processor {
public:
    using Map = std::function<void(const float* params, float* values)>;
    // mutesSilence: for effects without a tail that turn silence into noise (bit crushers).
    // Alone it is hardly heard, but the compressors that follow would bring it up.
    explicit AirwindowsProcessor(Map map, bool mutesSilence = false) : m_map(std::move(map)), m_mutes(mutesSilence) { reset(); }

    void prepare(float sampleRate) override { m_sr = sampleRate; reset(); }
    // These classes have no reset: a new instance starts from silence
    void reset() override {
        m_fx = std::make_unique<Effect>(nullptr);
        m_fx->setSampleRate(m_sr);
        m_silent = 1 << 24;
        m_gain = 0.f;
    }
    void process(float* L, float* R, int n, const float* params, const ProcessContext&, const NoteEvent*, int) override {
        float values[ParamCount] = {};
        m_map(params, values);
        for (int i = 0; i < ParamCount; ++i) m_fx->setParameter(i, std::clamp(values[i], 0.f, 1.f));
        float in = 0.f;
        if (m_mutes) for (int i = 0; i < n; ++i) in = std::max({ in, std::abs(L[i]), std::abs(R[i]) });
        float* io[2] = { L, R };
        m_fx->processReplacing(io, io, n);
        if (!m_mutes) return;
        m_silent = in > 1e-6f ? 0 : std::min(m_silent + n, 1 << 24);
        const float target = m_silent > m_sr * 0.05f ? 0.f : 1.f;
        for (int i = 0; i < n; ++i) {
            m_gain += (target - m_gain) * (target > m_gain ? 0.2f : 0.002f);   // opens at once, closes softly
            L[i] *= m_gain;
            R[i] *= m_gain;
        }
    }

private:
    Map m_map;
    bool m_mutes = false;
    int m_silent = 0;
    float m_gain = 0.f;
    float m_sr = 48000.f;
    std::unique_ptr<Effect> m_fx;
};

} // namespace halfstar::kit
