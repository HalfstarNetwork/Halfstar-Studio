#pragma once
// Halfstar Plugin Kit — runs an Airwindows effect class (Plugins/SDK/ThirdParty/airwindows)
// as a kit::Processor. `map` turns our parameter values into the effect's own (all 0..1).
#include "Processor.h"

#include <algorithm>
#include <functional>
#include <memory>

namespace halfstar::kit {

template <class Effect, int ParamCount>
class AirwindowsProcessor : public Processor {
public:
    using Map = std::function<void(const float* params, float* values)>;
    explicit AirwindowsProcessor(Map map) : m_map(std::move(map)) { reset(); }

    void prepare(float sampleRate) override { m_sr = sampleRate; reset(); }
    // These classes have no reset: a new instance starts from silence
    void reset() override {
        m_fx = std::make_unique<Effect>(nullptr);
        m_fx->setSampleRate(m_sr);
    }
    void process(float* L, float* R, int n, const float* params, const ProcessContext&, const NoteEvent*, int) override {
        float values[ParamCount] = {};
        m_map(params, values);
        for (int i = 0; i < ParamCount; ++i) m_fx->setParameter(i, std::clamp(values[i], 0.f, 1.f));
        float* io[2] = { L, R };
        m_fx->processReplacing(io, io, n);
    }

private:
    Map m_map;
    float m_sr = 48000.f;
    std::unique_ptr<Effect> m_fx;
};

} // namespace halfstar::kit
