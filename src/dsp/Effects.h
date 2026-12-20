#pragma once
// Built-in mixer effects.
#include "Dsp.h"
#include "core/Params.h"
#include <memory>

namespace halfstar::dsp {

struct EffectContext {
    float sampleRate = 48000.f;
    double bpm = 140.0;
    // Sidechain signal (output of another track), nullptr when unused
    const float* sideL = nullptr;
    const float* sideR = nullptr;
};

class Effect {
public:
    virtual ~Effect() = default;
    virtual void prepare(float sampleRate) = 0;
    virtual void reset() {}
    // In-place processing, params = real values (see effectParams())
    virtual void process(float* L, float* R, int n, const float* params, const EffectContext& ctx) = 0;
    // Current gain reduction (dB, for compressor/limiter metering)
    virtual float gainReductionDb() const { return 0.f; }
};

std::unique_ptr<Effect> createEffect(EffectType t);

} // namespace halfstar::dsp
