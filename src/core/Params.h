#pragma once
// Generic parameter descriptions (instruments, effects): the UI builds its
// controls automatically from these tables, and automation relies on them.
#include <QString>
#include <QStringList>
#include <vector>
#include <cmath>
#include <algorithm>

// Parameter tables of the native plugins (Plugins/Instruments, Plugins/Effects)
#include "Instruments/Halfstar808/Source/808Params.h"
#include "Instruments/HalfstarSynth/Source/SynthParams.h"
#include "Effects/HalfstarEQ/Source/EQParams.h"
#include "Effects/HalfstarCompressor/Source/CompressorParams.h"
#include "Effects/HalfstarReverb/Source/ReverbParams.h"
#include "Effects/HalfstarDelay/Source/DelayParams.h"
#include "Effects/HalfstarSaturation/Source/SaturationParams.h"
#include "Effects/HalfstarFilter/Source/FilterParams.h"
#include "Effects/HalfstarLimiter/Source/LimiterParams.h"
#include "Effects/HalfstarChorus/Source/ChorusParams.h"
#include "Effects/HalfstarPitchCorrect/Source/PitchCorrectParams.h"

namespace halfstar {

enum class ParamKind { Linear, Log, Int, Bool, Choice };

struct ParamInfo {
    QString name;        // display name
    float min = 0.f, max = 1.f, def = 0.f;
    ParamKind kind = ParamKind::Linear;
    QString unit;        // "dB", "s", "Hz", "%", "st"...
    QStringList choices; // for ParamKind::Choice
    QString group;       // visual grouping in the inspector
    QString help {};     // what it does, shown as a hint. Empty: looked up by its name (ParamHelp.cpp)

    float toValue(float norm) const {
        norm = std::clamp(norm, 0.f, 1.f);
        switch (kind) {
        case ParamKind::Log: return min * std::pow(max / min, norm);
        case ParamKind::Int: return std::round(min + norm * (max - min));
        case ParamKind::Bool: return norm >= 0.5f ? 1.f : 0.f;
        case ParamKind::Choice: return std::round(norm * float(std::max<qsizetype>(1, choices.size() - 1)));
        default: return min + norm * (max - min);
        }
    }
    float toNorm(float v) const {
        switch (kind) {
        case ParamKind::Log: return std::clamp(std::log(std::max(v, min) / min) / std::log(max / min), 0.f, 1.f);
        case ParamKind::Bool: return v >= 0.5f ? 1.f : 0.f;
        case ParamKind::Choice: return choices.size() > 1 ? std::clamp(v / float(choices.size() - 1), 0.f, 1.f) : 0.f;
        default: return max > min ? std::clamp((v - min) / (max - min), 0.f, 1.f) : 0.f;
        }
    }
    QString format(float v) const;
};

// A setting of a VST3 plugin from elsewhere, given a knob in the app: it can then be automated,
// and moved by an LFO, a macro or a controller. Such plugins only know values from 0 to 1.
struct PluginParam {
    unsigned id = 0;        // given by the plugin
    QString name, unit;
    int steps = 0;          // 0: continuous, 1: on / off
    float value = 0.f;      // from 0 to 1, or to the number of steps
    float def = 0.f;
    ParamInfo info() const;
};

// The values below are the types the core knows by name. Every other native plugin gets a
// value from NATIVE_TYPE_BASE up at run time (see instrumentForFeature): it describes its own
// parameters, so adding one never touches the core. Projects store such plugins by feature.
constexpr int NATIVE_TYPE_BASE = 1000;
enum class InstrumentType { Sampler = 0, Bass808 = 1, Synth = 2, Vst3 = 3, DrumPads = 4, SoundFont = 5 };
// Values are stored in projects: never reorder them
enum class EffectType { EQ = 0, Compressor, Reverb, Delay, Saturation, Filter, Limiter, Chorus, Vst3, PitchCorrect, Count };

const std::vector<ParamInfo>& instrumentParams(InstrumentType t);
const std::vector<ParamInfo>& effectParams(EffectType t);
// The parameter that holds the number of the sidechain track (its unit is "track"), or -1
int sidechainParam(EffectType t);
QString instrumentName(InstrumentType t);
QString effectName(EffectType t);
// Native plugins: "instrument:Synth", "effect:Reverb"... (see Plugins/*/ *.hsplugin "Provides")
QString nativeProvides(InstrumentType t);
QString nativeProvides(EffectType t);
bool isNative(InstrumentType t); // provided by a native VST3 plugin
// Type of a feature ("instrument:Keys", "effect:Pump"). A plugin that is missing or turned off
// still gets a type (without parameters), so projects using it keep their settings.
InstrumentType instrumentForFeature(const QString& feature);
EffectType effectForFeature(const QString& feature);
inline bool isDynamic(InstrumentType t) { return int(t) >= NATIVE_TYPE_BASE; }
inline bool isDynamic(EffectType t) { return int(t) >= NATIVE_TYPE_BASE; }
// Every native instrument / effect of the enabled plugins, in menu order
std::vector<InstrumentType> nativeInstruments();
std::vector<EffectType> nativeEffects();
std::vector<ParamInfo> fromSpecs(const kit::ParamTable& t);
std::vector<float> defaultValues(const std::vector<ParamInfo>& infos);

// Parameter indices (for readable DSP code)
namespace SamplerP { enum { Pitch, Fine, Attack, Decay, Sustain, Release, OneShot, Reverse, CutItself,
                            Cutoff, Resonance, Start, Slices, RootKey, End, Loop, LoopStart, Crossfade, Count }; }
// SoundFont and SFZ files (audio/SoundBank.h)
namespace BankP { enum { Transpose, Fine, Gain, Width, Velocity, Attack, Release, Cutoff, Resonance, Vibrato, Mono, Count }; }
// Of each drum pad, sixteen times in a row (see core/Pads.h)
namespace PadP { enum { Level, Pan, Pitch, Decay, Cutoff, Start, Choke, Reverse, Count }; }

} // namespace halfstar
