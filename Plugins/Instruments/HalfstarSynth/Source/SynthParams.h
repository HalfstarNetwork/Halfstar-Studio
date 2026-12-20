// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#pragma once
// Halfstar Synth — parameters (shared by the plugin and Halfstar Studio's editor)
#include "halfstar/kit/ParamSpec.h"

namespace halfstar {
namespace SynthP { enum { Wave1, Wave2, Osc2Semi, Detune, Osc2Mix, Unison, Spread, Sub, Noise,
                          Cutoff, Resonance, FilterEnv, FAttack, FDecay, FSustain, FRelease,
                          Attack, Decay, Sustain, Release, Glide, Mono, Count }; }

namespace params {
inline const std::vector<std::string>& waves() {
    static const std::vector<std::string> w = { "Saw", "Square", "Triangle", "Sine" };
    return w;
}
inline const kit::ParamTable& synth() {
    using namespace kit;
    static const ParamTable t = {
        C("Osc 1", waves(), 0, "Oscillators"),
        C("Osc 2", waves(), 1, "Oscillators"),
        P("Osc 2 tune", -24, 24, 0, Kind::Int, "st", "Oscillators"),
        P("Detune", 0, 50, 8, Kind::Linear, "ct", "Oscillators"),
        P("Osc 2 mix", 0, 1, 0.4f, Kind::Linear, "%", "Oscillators"),
        P("Unison", 1, 7, 1, Kind::Int, "voices", "Oscillators"),
        P("Width", 0, 1, 0.6f, Kind::Linear, "%", "Oscillators"),
        P("Sub", 0, 1, 0, Kind::Linear, "%", "Oscillators"),
        P("Noise", 0, 1, 0, Kind::Linear, "%", "Oscillators"),
        P("Cutoff", 40, 20000, 5000, Kind::Log, "Hz", "Filter"),
        P("Resonance", 0, 1, 0.15f, Kind::Linear, "%", "Filter"),
        P("Env amount", -1, 1, 0.25f, Kind::Linear, "%", "Filter"),
        P("F. attack", 0.001f, 4.f, 0.005f, Kind::Log, "s", "Filter"),
        P("F. decay", 0.01f, 5.f, 0.4f, Kind::Log, "s", "Filter"),
        P("F. sustain", 0, 1, 0.3f, Kind::Linear, "%", "Filter"),
        P("F. release", 0.005f, 5.f, 0.3f, Kind::Log, "s", "Filter"),
        P("Attack", 0.001f, 4.f, 0.005f, Kind::Log, "s", "Envelope"),
        P("Decay", 0.01f, 5.f, 0.6f, Kind::Log, "s", "Envelope"),
        P("Sustain", 0, 1, 0.7f, Kind::Linear, "%", "Envelope"),
        P("Release", 0.005f, 6.f, 0.35f, Kind::Log, "s", "Envelope"),
        P("Glide", 0.001f, 0.5f, 0.001f, Kind::Log, "s", "Voicing"),
        B("Mono", false, "Voicing"),
    };
    return t;
}
} // namespace params
} // namespace halfstar
