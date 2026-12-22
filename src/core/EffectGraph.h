#pragma once
// What the graph of an effect shows, as described by the "Graph" of its descriptor: which
// parameters are the points of an equalizer, the threshold of a compressor... Any plugin can have
// one (see Plugins/README.md).
#include "Params.h"
#include "halfstar/kit/EqBand.h"

#include <vector>

namespace halfstar {

struct EffectGraph {
    enum class Kind { None, Eq, Dynamics, Reduction, Filter, Bands, Decay, Tuner, Shape, Echoes, Hit, Level };
    // Numbers of parameters (-1: the effect does not have it)
    struct Band {
        int shape = -1, freq = -1, gain = -1, q = -1;
        dsp::EqBand::Shape fixedShape = dsp::EqBand::Off;   // when no parameter chooses it
        int fixedSlope = 12;
        QString group;      // of its parameters, when each band has its own
    };
    Kind kind = Kind::None;
    std::vector<Band> bands;
    int threshold = -1, ratio = -1, makeup = -1;
    float knee = 0;         // dB
    int type = -1, frequency = -1, resonance = -1, mix = -1;    // filter: low-pass, high-pass, band-pass
    std::vector<int> splits, gains;                             // bands: one gain more than there are splits

    bool moves = false;                                         // eq: only while the sound is loud
    int reference = -1;                                         // tuner: the pitch of A
    double beats = 4;                                           // level: how much of the song is shown
    bool follows = false;                                       // level: always at the same place of the beat
    int delay = -1;                                             // decay: milliseconds before the sound comes back

    // Drawn from what comes out of the effect (audio/EffectProbe.h)
    bool isMeasured() const { return kind >= Kind::Shape; }
    bool ownGroups() const { return !bands.empty() && !bands.front().group.isEmpty(); }

    static const EffectGraph& of(EffectType type);      // main thread
    // The filter of a band with these settings, exactly as the plugin sets it. Shape: Off when it does nothing
    dsp::EqBand::Shape shapeOf(const Band& b, const std::vector<ParamInfo>& infos, const std::vector<float>& values, int* slope = nullptr) const;
    dsp::EqBand filterOf(const Band& b, const std::vector<ParamInfo>& infos, const std::vector<float>& values, float sampleRate) const;
    // Level at the output of the compressor for a level at its input (dB)
    double outputLevel(double in, const std::vector<float>& values) const;
};

} // namespace halfstar
