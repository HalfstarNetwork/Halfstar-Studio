#pragma once
// Generic parameter descriptions (instruments, effects): the UI builds its
// controls automatically from these tables, and automation relies on them.
#include <QString>
#include <QStringList>
#include <vector>
#include <cmath>
#include <algorithm>

namespace halfstar {

enum class ParamKind { Linear, Log, Int, Bool, Choice };

struct ParamInfo {
    QString name;        // display name
    float min = 0.f, max = 1.f, def = 0.f;
    ParamKind kind = ParamKind::Linear;
    QString unit;        // "dB", "s", "Hz", "%", "st"...
    QStringList choices; // for ParamKind::Choice
    QString group;       // visual grouping in the inspector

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

enum class InstrumentType { Sampler = 0, Bass808 = 1, Synth = 2, Vst3 = 3 };
enum class EffectType { EQ = 0, Compressor, Reverb, Delay, Saturation, Filter, Limiter, Chorus, Vst3, Count };

const std::vector<ParamInfo>& instrumentParams(InstrumentType t);
const std::vector<ParamInfo>& effectParams(EffectType t);
QString instrumentName(InstrumentType t);
QString effectName(EffectType t);
std::vector<float> defaultValues(const std::vector<ParamInfo>& infos);

// Parameter indices (for readable DSP code)
namespace SamplerP { enum { Pitch, Fine, Attack, Decay, Sustain, Release, OneShot, Reverse, CutItself,
                            Cutoff, Resonance, Start, Slices, RootKey, Count }; }
namespace B808P { enum { Tune, Decay, Sustain, Release, Punch, PunchTime, Glide, GlideMode, Drive, Tone,
                         Click, Cutoff, Count }; }
namespace SynthP { enum { Wave1, Wave2, Osc2Semi, Detune, Osc2Mix, Unison, Spread, Sub, Noise,
                          Cutoff, Resonance, FilterEnv, FAttack, FDecay, FSustain, FRelease,
                          Attack, Decay, Sustain, Release, Glide, Mono, Count }; }
namespace EqP { enum { LowCut, LowGain, LowFreq, MidGain, MidFreq, MidQ, HighGain, HighFreq, HighCut, Count }; }
namespace CompP { enum { Threshold, Ratio, Attack, Release, Makeup, Sidechain, Mix, Count }; }
namespace RevP { enum { Size, Damping, Width, PreDelay, LowCut, Mix, Count }; }
namespace DelP { enum { Time, Feedback, PingPong, Tone, Mix, Count }; }
namespace SatP { enum { Drive, Type, Tone, Output, Mix, Count }; }
namespace FiltP { enum { Type, Freq, Resonance, Mix, Count }; }
namespace LimP { enum { Gain, Ceiling, Release, Count }; }
namespace ChoP { enum { Rate, Depth, Mix, Count }; }

// Built-in instrument presets
struct SynthPreset { QString name; std::vector<std::pair<int, float>> values; };
const std::vector<SynthPreset>& synthPresets();
struct B808Preset { QString name; std::vector<std::pair<int, float>> values; };
const std::vector<B808Preset>& b808Presets();

} // namespace halfstar
