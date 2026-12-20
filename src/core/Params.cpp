#include "Params.h"
#include <QObject>

namespace halfstar {

static ParamInfo P(const QString& n, float mn, float mx, float d, ParamKind k = ParamKind::Linear,
                   const QString& unit = {}, const QString& group = {}, const QStringList& ch = {}) {
    ParamInfo p; p.name = n; p.min = mn; p.max = mx; p.def = d; p.kind = k; p.unit = unit; p.group = group; p.choices = ch;
    return p;
}
static ParamInfo C(const QString& n, const QStringList& ch, int d, const QString& group = {}) {
    return P(n, 0, float(ch.size() - 1), float(d), ParamKind::Choice, {}, group, ch);
}
static ParamInfo B(const QString& n, bool d, const QString& group = {}) {
    return P(n, 0, 1, d ? 1.f : 0.f, ParamKind::Bool, {}, group);
}

QString ParamInfo::format(float v) const {
    switch (kind) {
    case ParamKind::Bool: return v >= 0.5f ? QStringLiteral("On") : QStringLiteral("Off");
    case ParamKind::Choice: {
        int i = int(std::round(v));
        return (i >= 0 && i < choices.size()) ? choices[i] : QString::number(i);
    }
    case ParamKind::Int: return QString::number(int(std::round(v))) + (unit.isEmpty() ? QString() : " " + unit);
    default: break;
    }
    if (unit == "s") {
        if (v < 1.f) return QString::number(v * 1000.f, 'f', v < 0.01f ? 1 : 0) + " ms";
        return QString::number(v, 'f', 2) + " s";
    }
    if (unit == "Hz") {
        if (v >= 1000.f) return QString::number(v / 1000.f, 'f', 1) + " kHz";
        return QString::number(v, 'f', v < 10 ? 2 : 0) + " Hz";
    }
    if (unit == "%") return QString::number(int(std::round(v * 100.f))) + " %";
    if (unit == "ms") return QString::number(v, 'f', v < 10 ? 1 : 0) + " ms";
    return QString::number(v, 'f', std::abs(v) < 10 ? 1 : 0) + (unit.isEmpty() ? QString() : " " + unit);
}

std::vector<ParamInfo> fromSpecs(const kit::ParamTable& t) {
    std::vector<ParamInfo> out;
    out.reserve(t.size());
    for (const auto& s : t) {
        ParamInfo p;
        p.name = QString::fromStdString(s.name);
        p.min = s.min; p.max = s.max; p.def = s.def;
        p.kind = ParamKind(int(s.kind));
        p.unit = QString::fromStdString(s.unit);
        p.group = QString::fromStdString(s.group);
        for (const auto& c : s.choices) p.choices << QString::fromStdString(c);
        out.push_back(p);
    }
    return out;
}

QString nativeProvides(InstrumentType t) {
    switch (t) {
    case InstrumentType::Synth: return QStringLiteral("instrument:Synth");
    case InstrumentType::Bass808: return QStringLiteral("instrument:808");
    default: return {};
    }
}

QString nativeProvides(EffectType t) {
    if (t == EffectType::Vst3 || t == EffectType::Count) return {};
    return QStringLiteral("effect:") + effectName(t);
}

bool isNative(InstrumentType t) { return !nativeProvides(t).isEmpty(); }

std::vector<float> defaultValues(const std::vector<ParamInfo>& infos) {
    std::vector<float> v; v.reserve(infos.size());
    for (auto& i : infos) v.push_back(i.def);
    return v;
}

const std::vector<ParamInfo>& instrumentParams(InstrumentType t) {
    static const std::vector<ParamInfo> sampler = {
        P("Pitch", -24, 24, 0, ParamKind::Int, "st", "Sound"),
        P("Fine tune", -100, 100, 0, ParamKind::Linear, "ct", "Sound"),
        P("Attack", 0.001f, 2.f, 0.001f, ParamKind::Log, "s", "Envelope"),
        P("Decay", 0.01f, 5.f, 0.5f, ParamKind::Log, "s", "Envelope"),
        P("Sustain", 0, 1, 1, ParamKind::Linear, "%", "Envelope"),
        P("Release", 0.005f, 5.f, 0.08f, ParamKind::Log, "s", "Envelope"),
        B("One-shot", true, "Playback"),
        B("Reverse", false, "Playback"),
        B("Cut itself", false, "Playback"),
        P("Cutoff", 20, 20000, 20000, ParamKind::Log, "Hz", "Filter"),
        P("Resonance", 0, 1, 0, ParamKind::Linear, "%", "Filter"),
        P("Start", 0, 0.99f, 0, ParamKind::Linear, "%", "Playback"),
        C("Slicing", { "Off", "4 slices", "8 slices", "16 slices", "Auto (transients)" }, 0, "Slicer"),
        P("Root note", 24, 96, 60, ParamKind::Int, {}, "Sound"),
    };
    static const std::vector<ParamInfo> b808 = fromSpecs(params::bass808());
    static const std::vector<ParamInfo> synth = fromSpecs(params::synth());
    static const std::vector<ParamInfo> none = {};
    switch (t) {
    case InstrumentType::Sampler: return sampler;
    case InstrumentType::Bass808: return b808;
    case InstrumentType::Synth: return synth;
    default: return none;
    }
}

const std::vector<ParamInfo>& effectParams(EffectType t) {
    static const std::vector<ParamInfo> eq = fromSpecs(params::eq());
    static const std::vector<ParamInfo> comp = fromSpecs(params::compressor());
    static const std::vector<ParamInfo> rev = fromSpecs(params::reverb());
    static const std::vector<ParamInfo> del = fromSpecs(params::delay());
    static const std::vector<ParamInfo> sat = fromSpecs(params::saturation());
    static const std::vector<ParamInfo> filt = fromSpecs(params::filter());
    static const std::vector<ParamInfo> lim = fromSpecs(params::limiter());
    static const std::vector<ParamInfo> cho = fromSpecs(params::chorus());
    static const std::vector<ParamInfo> none = {};
    switch (t) {
    case EffectType::EQ: return eq;
    case EffectType::Compressor: return comp;
    case EffectType::Reverb: return rev;
    case EffectType::Delay: return del;
    case EffectType::Saturation: return sat;
    case EffectType::Filter: return filt;
    case EffectType::Limiter: return lim;
    case EffectType::Chorus: return cho;
    default: return none;
    }
}

QString instrumentName(InstrumentType t) {
    switch (t) {
    case InstrumentType::Sampler: return QStringLiteral("Sampler");
    case InstrumentType::Bass808: return QStringLiteral("808");
    case InstrumentType::Synth: return QStringLiteral("Synth");
    case InstrumentType::Vst3: return QStringLiteral("VST3");
    }
    return {};
}

QString effectName(EffectType t) {
    switch (t) {
    case EffectType::EQ: return QStringLiteral("EQ");
    case EffectType::Compressor: return QStringLiteral("Compressor");
    case EffectType::Reverb: return QStringLiteral("Reverb");
    case EffectType::Delay: return QStringLiteral("Delay");
    case EffectType::Saturation: return QStringLiteral("Saturation");
    case EffectType::Filter: return QStringLiteral("Filter");
    case EffectType::Limiter: return QStringLiteral("Limiter");
    case EffectType::Chorus: return QStringLiteral("Chorus");
    case EffectType::Vst3: return QStringLiteral("VST3 plugin");
    default: return {};
    }
}

const std::vector<SynthPreset>& synthPresets() {
    using namespace SynthP;
    static const std::vector<SynthPreset> p = {
        { "Pluck", { {Wave1,0},{Wave2,1},{Osc2Mix,0.35f},{Unison,3},{Detune,12},{Cutoff,900},{Resonance,0.2f},{FilterEnv,0.7f},
                     {FAttack,0.001f},{FDecay,0.25f},{FSustain,0},{FRelease,0.2f},{Attack,0.001f},{Decay,0.45f},{Sustain,0},{Release,0.3f},{Mono,0},{Sub,0},{Noise,0} } },
        { "Soft pad", { {Wave1,0},{Wave2,2},{Osc2Mix,0.5f},{Unison,5},{Detune,18},{Spread,0.9f},{Cutoff,2200},{Resonance,0.1f},{FilterEnv,0.2f},
                        {FAttack,1.2f},{FDecay,2},{FSustain,0.6f},{FRelease,2},{Attack,0.8f},{Decay,1.5f},{Sustain,0.8f},{Release,2.2f},{Mono,0},{Sub,0},{Noise,0.03f} } },
        { "Lead", { {Wave1,0},{Wave2,1},{Osc2Mix,0.5f},{Osc2Semi,12},{Unison,3},{Detune,10},{Cutoff,4500},{Resonance,0.25f},{FilterEnv,0.3f},
                    {Attack,0.005f},{Decay,0.3f},{Sustain,0.8f},{Release,0.2f},{Glide,0.06f},{Mono,1},{Sub,0},{Noise,0} } },
        { "Bell", { {Wave1,3},{Wave2,2},{Osc2Semi,19},{Osc2Mix,0.45f},{Unison,1},{Cutoff,9000},{Resonance,0},{FilterEnv,0},
                      {Attack,0.001f},{Decay,1.4f},{Sustain,0},{Release,1.2f},{Mono,0},{Sub,0},{Noise,0} } },
        { "Electric piano", { {Wave1,2},{Wave2,3},{Osc2Semi,12},{Osc2Mix,0.3f},{Unison,1},{Cutoff,2500},{Resonance,0.05f},{FilterEnv,0.4f},
                                {FAttack,0.001f},{FDecay,0.6f},{FSustain,0.2f},{Attack,0.002f},{Decay,1.8f},{Sustain,0.15f},{Release,0.4f},{Mono,0},{Sub,0},{Noise,0} } },
        { "Synth bass", { {Wave1,1},{Wave2,0},{Osc2Semi,-12},{Osc2Mix,0.4f},{Unison,1},{Cutoff,700},{Resonance,0.3f},{FilterEnv,0.5f},
                            {FAttack,0.001f},{FDecay,0.3f},{FSustain,0.2f},{Attack,0.002f},{Decay,0.4f},{Sustain,0.8f},{Release,0.1f},{Mono,1},{Glide,0.04f},{Sub,0.5f},{Noise,0} } },
        { "Strings", { {Wave1,0},{Wave2,0},{Osc2Mix,0.5f},{Unison,7},{Detune,22},{Spread,1},{Cutoff,3500},{Resonance,0.05f},{FilterEnv,0.1f},
                      {Attack,0.35f},{Decay,1},{Sustain,0.9f},{Release,0.9f},{Mono,0},{Sub,0},{Noise,0} } },
    };
    return p;
}

const std::vector<B808Preset>& b808Presets() {
    using namespace B808P;
    static const std::vector<B808Preset> p = {
        { "Clean 808", { {Decay,1.8f},{Sustain,0.0f},{Punch,7},{PunchTime,0.04f},{Drive,0.1f},{Tone,0.1f},{Click,0.15f},{Cutoff,8000} } },
        { "Drill 808 (glide)", { {Decay,2.5f},{Sustain,0.2f},{Punch,10},{PunchTime,0.05f},{Glide,0.12f},{GlideMode,0},{Drive,0.45f},{Tone,0.35f},{Click,0.3f},{Cutoff,12000} } },
        { "Distorted 808", { {Decay,1.5f},{Sustain,0.1f},{Punch,12},{PunchTime,0.03f},{Drive,0.85f},{Tone,0.6f},{Click,0.35f},{Cutoff,7000} } },
        { "Short 808 (boom bap)", { {Decay,0.45f},{Sustain,0},{Punch,6},{PunchTime,0.03f},{Drive,0.2f},{Tone,0.2f},{Click,0.4f},{Cutoff,6000} } },
        { "Deep sub", { {Decay,3.0f},{Sustain,0.6f},{Punch,3},{PunchTime,0.02f},{Drive,0.0f},{Tone,0.0f},{Click,0.05f},{Cutoff,3000} } },
    };
    return p;
}

} // namespace halfstar
