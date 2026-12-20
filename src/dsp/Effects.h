#pragma once
// Effets intégrés de la table de mixage.
#include "Dsp.h"
#include "core/Params.h"
#include <memory>

namespace halfstar::dsp {

struct EffectContext {
    float sampleRate = 48000.f;
    double bpm = 140.0;
    // Signal de sidechain (sortie d'une autre piste), nullptr si aucun
    const float* sideL = nullptr;
    const float* sideR = nullptr;
};

class Effect {
public:
    virtual ~Effect() = default;
    virtual void prepare(float sampleRate) = 0;
    virtual void reset() {}
    // Traitement en place, params = valeurs réelles (cf. effectParams())
    virtual void process(float* L, float* R, int n, const float* params, const EffectContext& ctx) = 0;
    // Réduction de gain courante (dB, pour l'affichage du compresseur/limiteur)
    virtual float gainReductionDb() const { return 0.f; }
};

std::unique_ptr<Effect> createEffect(EffectType t);

} // namespace halfstar::dsp
