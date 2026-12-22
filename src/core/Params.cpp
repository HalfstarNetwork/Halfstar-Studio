#include "Params.h"
#include "NativePlugins.h"
#include "Project.h"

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

ParamInfo PluginParam::info() const {
    ParamInfo i;
    i.name = name;
    i.max = float(std::max(1, steps));
    i.def = def;
    i.kind = steps == 0 ? ParamKind::Linear : steps == 1 ? ParamKind::Bool : ParamKind::Int;
    i.unit = steps == 0 ? QStringLiteral("%") : QString();
    i.group = QStringLiteral("Plugin");
    return i;
}

QString ParamInfo::format(float v) const {
    switch (kind) {
    case ParamKind::Bool: return v >= 0.5f ? QStringLiteral("On") : QStringLiteral("Off");
    case ParamKind::Choice: {
        int i = int(std::round(v));
        return (i >= 0 && i < choices.size()) ? choices[i] : QString::number(i);
    }
    case ParamKind::Int:
        if (unit == "track") return v < 0.5f ? QStringLiteral("None") : QStringLiteral("Track %1").arg(int(std::round(v)));
        if (unit == "key") return noteName(int(std::round(v)));
        return QString::number(int(std::round(v))) + (unit.isEmpty() ? QString() : " " + unit);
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
    default: return isDynamic(t) ? native::feature(int(t)) : QString();
    }
}

QString nativeProvides(EffectType t) {
    if (isDynamic(t)) return native::feature(int(t));
    if (t == EffectType::Vst3 || t == EffectType::Count) return {};
    return QStringLiteral("effect:") + effectName(t);
}

InstrumentType instrumentForFeature(const QString& feature) {
    for (auto t : { InstrumentType::Synth, InstrumentType::Bass808 }) if (nativeProvides(t) == feature) return t;
    return InstrumentType(native::typeFor(feature));
}

int sidechainParam(EffectType t) {
    if (t == EffectType::Vst3) return -1;
    const auto& infos = effectParams(t);
    for (size_t i = 0; i < infos.size(); ++i) if (infos[i].unit == QStringLiteral("track")) return int(i);
    return -1;
}

EffectType effectForFeature(const QString& feature) {
    for (int i = 0; i < int(EffectType::Count); ++i) if (nativeProvides(EffectType(i)) == feature) return EffectType(i);
    return EffectType(native::typeFor(feature));
}

std::vector<InstrumentType> nativeInstruments() {
    std::vector<InstrumentType> l;
    for (const QString& f : native::features(QStringLiteral("instrument:"))) l.push_back(instrumentForFeature(f));
    return l;
}

std::vector<EffectType> nativeEffects() {
    std::vector<EffectType> l;
    for (const QString& f : native::features(QStringLiteral("effect:"))) l.push_back(effectForFeature(f));
    return l;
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
        P("Start", 0, 0.99f, 0, ParamKind::Linear, "%", "Part played"),
        C("Slicing", { "Off", "4 slices", "8 slices", "16 slices", "Auto (transients)", "By hand" }, 0, "Slicer"),
        P("Root note", 24, 96, 60, ParamKind::Int, {}, "Sound"),
        P("End", 0.01f, 1, 1, ParamKind::Linear, "%", "Part played"),
        C("Loop", { "Off", "Forward", "Back and forth" }, 0, "Loop"),
        P("Loop start", 0, 0.99f, 0, ParamKind::Linear, "%", "Loop"),
        P("Crossfade", 0, 0.5f, 0.02f, ParamKind::Linear, "s", "Loop"),
    };
    static const std::vector<ParamInfo> bank = {
        P("Transpose", -24, 24, 0, ParamKind::Int, "st", "Sound"),
        P("Fine tune", -100, 100, 0, ParamKind::Linear, "ct", "Sound"),
        P("Gain", -24, 24, 0, ParamKind::Linear, "dB", "Sound"),
        P("Width", 0, 1, 1, ParamKind::Linear, "%", "Sound"),
        P("Velocity", 0, 1, 1, ParamKind::Linear, "%", "Playing"),
        P("Attack", 0.001f, 2.f, 0.001f, ParamKind::Log, "s", "Envelope"),
        P("Release", 0.1f, 10.f, 1.f, ParamKind::Log, "x", "Envelope"),
        P("Cutoff", 20, 20000, 20000, ParamKind::Log, "Hz", "Filter"),
        P("Resonance", 0, 1, 0, ParamKind::Linear, "%", "Filter"),
        P("Vibrato", 0, 1, 0, ParamKind::Linear, "%", "Playing"),
        B("One note at a time", false, "Playing"),
    };
    static const std::vector<ParamInfo> pads = [] {
        std::vector<ParamInfo> l;
        for (int i = 1; i <= 16; ++i) {
            // "Decay · pad 3": automation lanes say which pad they move
            const QString of = QStringLiteral(" · pad %1").arg(i), group = QStringLiteral("Pad %1").arg(i);
            l.push_back(P("Level" + of, 0, 1, 0.8f, ParamKind::Linear, "%", group));
            l.push_back(P("Pan" + of, -1, 1, 0, ParamKind::Linear, "%", group));
            l.push_back(P("Pitch" + of, -24, 24, 0, ParamKind::Linear, "st", group));
            l.push_back(P("Decay" + of, 0.02f, 10, 10, ParamKind::Log, "s", group));
            l.push_back(P("Cutoff" + of, 100, 20000, 20000, ParamKind::Log, "Hz", group));
            l.push_back(P("Start" + of, 0, 0.99f, 0, ParamKind::Linear, "%", group));
            l.push_back(C("Choke" + of, { "Off", "Group 1", "Group 2", "Group 3", "Group 4" }, 0, group));
            l.push_back(B("Reverse" + of, false, group));
        }
        return l;
    }();
    static const std::vector<ParamInfo> b808 = fromSpecs(params::bass808());
    static const std::vector<ParamInfo> synth = fromSpecs(params::synth());
    static const std::vector<ParamInfo> none = {};
    switch (t) {
    case InstrumentType::Sampler: return sampler;
    case InstrumentType::DrumPads: return pads;
    case InstrumentType::SoundFont: return bank;
    case InstrumentType::Bass808: return b808;
    case InstrumentType::Synth: return synth;
    default: return isDynamic(t) ? native::params(int(t)) : none;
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
    static const std::vector<ParamInfo> pitch = fromSpecs(params::pitchCorrect());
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
    case EffectType::PitchCorrect: return pitch;
    default: return isDynamic(t) ? native::params(int(t)) : none;
    }
}

QString instrumentName(InstrumentType t) {
    switch (t) {
    case InstrumentType::Sampler: return QStringLiteral("Sampler");
    case InstrumentType::Bass808: return QStringLiteral("808");
    case InstrumentType::Synth: return QStringLiteral("Synth");
    case InstrumentType::Vst3: return QStringLiteral("VST3");
    case InstrumentType::DrumPads: return QStringLiteral("Drum pads");
    case InstrumentType::SoundFont: return QStringLiteral("SoundFont");
    }
    return isDynamic(t) ? native::name(int(t)) : QString();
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
    case EffectType::PitchCorrect: return QStringLiteral("Pitch Correct");
    default: return isDynamic(t) ? native::name(int(t)) : QString();
    }
}

} // namespace halfstar
