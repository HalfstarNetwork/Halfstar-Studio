// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#pragma once
// Halfstar Pitch Correct — parameters (shared by the plugin and Halfstar Studio's editor)
#include "halfstar/kit/ParamSpec.h"

namespace halfstar {
namespace PitchP { enum { Key, Scale, Speed, Amount, Low, Mix, Count }; }

namespace params {
inline const kit::ParamTable& pitchCorrect() {
    using namespace kit;
    static const ParamTable t = {
        C("Key", { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 0),
        C("Scale", { "Chromatic", "Major", "Minor", "Harmonic minor", "Major pentatonic", "Minor pentatonic", "Dorian", "Phrygian" }, 2),
        P("Retune speed", 0, 200, 25, Kind::Linear, "ms"),
        P("Amount", 0, 1, 1, Kind::Linear, "%"),
        P("Lowest note", 50, 300, 80, Kind::Log, "Hz"),
        P("Mix", 0, 1, 1, Kind::Linear, "%"),
    };
    return t;
}
} // namespace params
} // namespace halfstar
