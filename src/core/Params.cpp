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
    case ParamKind::Bool: return v >= 0.5f ? QStringLiteral("Oui") : QStringLiteral("Non");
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

std::vector<float> defaultValues(const std::vector<ParamInfo>& infos) {
    std::vector<float> v; v.reserve(infos.size());
    for (auto& i : infos) v.push_back(i.def);
    return v;
}

const std::vector<ParamInfo>& instrumentParams(InstrumentType t) {
    static const QStringList waves = { "Scie", "Carré", "Triangle", "Sinus" };
    static const std::vector<ParamInfo> sampler = {
        P("Hauteur", -24, 24, 0, ParamKind::Int, "st", "Son"),
        P("Accord fin", -100, 100, 0, ParamKind::Linear, "ct", "Son"),
        P("Attaque", 0.001f, 2.f, 0.001f, ParamKind::Log, "s", "Enveloppe"),
        P("Déclin", 0.01f, 5.f, 0.5f, ParamKind::Log, "s", "Enveloppe"),
        P("Maintien", 0, 1, 1, ParamKind::Linear, "%", "Enveloppe"),
        P("Relâchement", 0.005f, 5.f, 0.08f, ParamKind::Log, "s", "Enveloppe"),
        B("One-shot", true, "Lecture"),
        B("Inverser", false, "Lecture"),
        B("Couper (mono)", false, "Lecture"),
        P("Filtre", 20, 20000, 20000, ParamKind::Log, "Hz", "Filtre"),
        P("Résonance", 0, 1, 0, ParamKind::Linear, "%", "Filtre"),
        P("Début", 0, 0.99f, 0, ParamKind::Linear, "%", "Lecture"),
        C("Découpage", { "Aucun", "4 tranches", "8 tranches", "16 tranches", "Auto (transitoires)" }, 0, "Découpe"),
        P("Note racine", 24, 96, 60, ParamKind::Int, {}, "Son"),
    };
    static const std::vector<ParamInfo> b808 = {
        P("Accord", -12, 12, 0, ParamKind::Int, "st", "Son"),
        P("Déclin", 0.05f, 6.f, 1.6f, ParamKind::Log, "s", "Enveloppe"),
        P("Maintien", 0, 1, 0, ParamKind::Linear, "%", "Enveloppe"),
        P("Relâchement", 0.005f, 1.f, 0.06f, ParamKind::Log, "s", "Enveloppe"),
        P("Punch", 0, 24, 9, ParamKind::Linear, "st", "Attaque"),
        P("Durée punch", 0.005f, 0.3f, 0.045f, ParamKind::Log, "s", "Attaque"),
        P("Glide", 0.005f, 0.6f, 0.09f, ParamKind::Log, "s", "Glide"),
        C("Mode glide", { "Notes slide", "Toujours (legato)", "Jamais" }, 0, "Glide"),
        P("Distorsion", 0, 1, 0.3f, ParamKind::Linear, "%", "Couleur"),
        P("Ton", 0, 1, 0.25f, ParamKind::Linear, "%", "Couleur"),
        P("Click", 0, 1, 0.25f, ParamKind::Linear, "%", "Attaque"),
        P("Filtre", 100, 20000, 9000, ParamKind::Log, "Hz", "Couleur"),
    };
    static const std::vector<ParamInfo> synth = {
        C("Osc 1", waves, 0, "Oscillateurs"),
        C("Osc 2", waves, 1, "Oscillateurs"),
        P("Osc 2 accord", -24, 24, 0, ParamKind::Int, "st", "Oscillateurs"),
        P("Désaccord", 0, 50, 8, ParamKind::Linear, "ct", "Oscillateurs"),
        P("Mix osc 2", 0, 1, 0.4f, ParamKind::Linear, "%", "Oscillateurs"),
        P("Unisson", 1, 7, 1, ParamKind::Int, "voix", "Oscillateurs"),
        P("Largeur", 0, 1, 0.6f, ParamKind::Linear, "%", "Oscillateurs"),
        P("Sub", 0, 1, 0, ParamKind::Linear, "%", "Oscillateurs"),
        P("Bruit", 0, 1, 0, ParamKind::Linear, "%", "Oscillateurs"),
        P("Filtre", 40, 20000, 5000, ParamKind::Log, "Hz", "Filtre"),
        P("Résonance", 0, 1, 0.15f, ParamKind::Linear, "%", "Filtre"),
        P("Env. filtre", -1, 1, 0.25f, ParamKind::Linear, "%", "Filtre"),
        P("F. attaque", 0.001f, 4.f, 0.005f, ParamKind::Log, "s", "Filtre"),
        P("F. déclin", 0.01f, 5.f, 0.4f, ParamKind::Log, "s", "Filtre"),
        P("F. maintien", 0, 1, 0.3f, ParamKind::Linear, "%", "Filtre"),
        P("F. relâch.", 0.005f, 5.f, 0.3f, ParamKind::Log, "s", "Filtre"),
        P("Attaque", 0.001f, 4.f, 0.005f, ParamKind::Log, "s", "Enveloppe"),
        P("Déclin", 0.01f, 5.f, 0.6f, ParamKind::Log, "s", "Enveloppe"),
        P("Maintien", 0, 1, 0.7f, ParamKind::Linear, "%", "Enveloppe"),
        P("Relâchement", 0.005f, 6.f, 0.35f, ParamKind::Log, "s", "Enveloppe"),
        P("Glide", 0.001f, 0.5f, 0.001f, ParamKind::Log, "s", "Jeu"),
        B("Mono", false, "Jeu"),
    };
    static const std::vector<ParamInfo> none = {};
    switch (t) {
    case InstrumentType::Sampler: return sampler;
    case InstrumentType::Bass808: return b808;
    case InstrumentType::Synth: return synth;
    default: return none;
    }
}

const std::vector<ParamInfo>& effectParams(EffectType t) {
    static const std::vector<ParamInfo> eq = {
        P("Coupe-bas", 20, 1000, 20, ParamKind::Log, "Hz"),
        P("Graves", -18, 18, 0, ParamKind::Linear, "dB"),
        P("Fréq. graves", 40, 500, 110, ParamKind::Log, "Hz"),
        P("Médiums", -18, 18, 0, ParamKind::Linear, "dB"),
        P("Fréq. médiums", 150, 8000, 1000, ParamKind::Log, "Hz"),
        P("Largeur méd.", 0.3f, 6, 1, ParamKind::Log),
        P("Aigus", -18, 18, 0, ParamKind::Linear, "dB"),
        P("Fréq. aigus", 2000, 16000, 8000, ParamKind::Log, "Hz"),
        P("Coupe-haut", 1000, 20000, 20000, ParamKind::Log, "Hz"),
    };
    static const std::vector<ParamInfo> comp = {
        P("Seuil", -60, 0, -18, ParamKind::Linear, "dB"),
        P("Ratio", 1, 20, 4, ParamKind::Log, ":1"),
        P("Attaque", 0.1f, 100, 8, ParamKind::Log, "ms"),
        P("Relâchement", 10, 1000, 120, ParamKind::Log, "ms"),
        P("Gain", 0, 24, 0, ParamKind::Linear, "dB"),
        P("Sidechain (piste)", 0, 32, 0, ParamKind::Int),
        P("Mix", 0, 1, 1, ParamKind::Linear, "%"),
    };
    static const std::vector<ParamInfo> rev = {
        P("Taille", 0, 1, 0.6f, ParamKind::Linear, "%"),
        P("Amorti", 0, 1, 0.45f, ParamKind::Linear, "%"),
        P("Largeur", 0, 1, 1, ParamKind::Linear, "%"),
        P("Pré-délai", 0, 120, 10, ParamKind::Linear, "ms"),
        P("Coupe-bas", 20, 1000, 200, ParamKind::Log, "Hz"),
        P("Mix", 0, 1, 0.25f, ParamKind::Linear, "%"),
    };
    static const std::vector<ParamInfo> del = {
        C("Temps", { "1/4", "1/8", "1/8 pointé", "1/16", "1/4 triolet", "1/8 triolet", "1/2" }, 2),
        P("Répétitions", 0, 0.95f, 0.35f, ParamKind::Linear, "%"),
        B("Ping-pong", true),
        P("Ton", 500, 20000, 6000, ParamKind::Log, "Hz"),
        P("Mix", 0, 1, 0.25f, ParamKind::Linear, "%"),
    };
    static const std::vector<ParamInfo> sat = {
        P("Drive", 0, 1, 0.3f, ParamKind::Linear, "%"),
        C("Type", { "Douce", "Dure", "Lampe", "Bitcrush" }, 0),
        P("Ton", 500, 20000, 16000, ParamKind::Log, "Hz"),
        P("Sortie", -18, 6, 0, ParamKind::Linear, "dB"),
        P("Mix", 0, 1, 1, ParamKind::Linear, "%"),
    };
    static const std::vector<ParamInfo> filt = {
        C("Type", { "Passe-bas", "Passe-haut", "Passe-bande" }, 0),
        P("Fréquence", 20, 20000, 20000, ParamKind::Log, "Hz"),
        P("Résonance", 0, 1, 0.2f, ParamKind::Linear, "%"),
        P("Mix", 0, 1, 1, ParamKind::Linear, "%"),
    };
    static const std::vector<ParamInfo> lim = {
        P("Gain", 0, 24, 0, ParamKind::Linear, "dB"),
        P("Plafond", -12, 0, -0.3f, ParamKind::Linear, "dB"),
        P("Relâchement", 1, 500, 60, ParamKind::Log, "ms"),
    };
    static const std::vector<ParamInfo> cho = {
        P("Vitesse", 0.05f, 5, 0.6f, ParamKind::Log, "Hz"),
        P("Profondeur", 0, 1, 0.5f, ParamKind::Linear, "%"),
        P("Mix", 0, 1, 0.5f, ParamKind::Linear, "%"),
    };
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
    case InstrumentType::Synth: return QStringLiteral("Synthé");
    case InstrumentType::Vst3: return QStringLiteral("VST3");
    }
    return {};
}

QString effectName(EffectType t) {
    switch (t) {
    case EffectType::EQ: return QStringLiteral("Égaliseur");
    case EffectType::Compressor: return QStringLiteral("Compresseur");
    case EffectType::Reverb: return QStringLiteral("Réverb");
    case EffectType::Delay: return QStringLiteral("Délai");
    case EffectType::Saturation: return QStringLiteral("Saturation");
    case EffectType::Filter: return QStringLiteral("Filtre");
    case EffectType::Limiter: return QStringLiteral("Limiteur");
    case EffectType::Chorus: return QStringLiteral("Chorus");
    case EffectType::Vst3: return QStringLiteral("Plugin VST3");
    default: return {};
    }
}

const std::vector<SynthPreset>& synthPresets() {
    using namespace SynthP;
    static const std::vector<SynthPreset> p = {
        { "Pluck", { {Wave1,0},{Wave2,1},{Osc2Mix,0.35f},{Unison,3},{Detune,12},{Cutoff,900},{Resonance,0.2f},{FilterEnv,0.7f},
                     {FAttack,0.001f},{FDecay,0.25f},{FSustain,0},{FRelease,0.2f},{Attack,0.001f},{Decay,0.45f},{Sustain,0},{Release,0.3f},{Mono,0},{Sub,0},{Noise,0} } },
        { "Pad doux", { {Wave1,0},{Wave2,2},{Osc2Mix,0.5f},{Unison,5},{Detune,18},{Spread,0.9f},{Cutoff,2200},{Resonance,0.1f},{FilterEnv,0.2f},
                        {FAttack,1.2f},{FDecay,2},{FSustain,0.6f},{FRelease,2},{Attack,0.8f},{Decay,1.5f},{Sustain,0.8f},{Release,2.2f},{Mono,0},{Sub,0},{Noise,0.03f} } },
        { "Lead", { {Wave1,0},{Wave2,1},{Osc2Mix,0.5f},{Osc2Semi,12},{Unison,3},{Detune,10},{Cutoff,4500},{Resonance,0.25f},{FilterEnv,0.3f},
                    {Attack,0.005f},{Decay,0.3f},{Sustain,0.8f},{Release,0.2f},{Glide,0.06f},{Mono,1},{Sub,0},{Noise,0} } },
        { "Cloche", { {Wave1,3},{Wave2,2},{Osc2Semi,19},{Osc2Mix,0.45f},{Unison,1},{Cutoff,9000},{Resonance,0},{FilterEnv,0},
                      {Attack,0.001f},{Decay,1.4f},{Sustain,0},{Release,1.2f},{Mono,0},{Sub,0},{Noise,0} } },
        { "Piano électrique", { {Wave1,2},{Wave2,3},{Osc2Semi,12},{Osc2Mix,0.3f},{Unison,1},{Cutoff,2500},{Resonance,0.05f},{FilterEnv,0.4f},
                                {FAttack,0.001f},{FDecay,0.6f},{FSustain,0.2f},{Attack,0.002f},{Decay,1.8f},{Sustain,0.15f},{Release,0.4f},{Mono,0},{Sub,0},{Noise,0} } },
        { "Basse synthé", { {Wave1,1},{Wave2,0},{Osc2Semi,-12},{Osc2Mix,0.4f},{Unison,1},{Cutoff,700},{Resonance,0.3f},{FilterEnv,0.5f},
                            {FAttack,0.001f},{FDecay,0.3f},{FSustain,0.2f},{Attack,0.002f},{Decay,0.4f},{Sustain,0.8f},{Release,0.1f},{Mono,1},{Glide,0.04f},{Sub,0.5f},{Noise,0} } },
        { "Cordes", { {Wave1,0},{Wave2,0},{Osc2Mix,0.5f},{Unison,7},{Detune,22},{Spread,1},{Cutoff,3500},{Resonance,0.05f},{FilterEnv,0.1f},
                      {Attack,0.35f},{Decay,1},{Sustain,0.9f},{Release,0.9f},{Mono,0},{Sub,0},{Noise,0} } },
    };
    return p;
}

const std::vector<B808Preset>& b808Presets() {
    using namespace B808P;
    static const std::vector<B808Preset> p = {
        { "808 propre", { {Decay,1.8f},{Sustain,0.0f},{Punch,7},{PunchTime,0.04f},{Drive,0.1f},{Tone,0.1f},{Click,0.15f},{Cutoff,8000} } },
        { "808 drill (glide)", { {Decay,2.5f},{Sustain,0.2f},{Punch,10},{PunchTime,0.05f},{Glide,0.12f},{GlideMode,0},{Drive,0.45f},{Tone,0.35f},{Click,0.3f},{Cutoff,12000} } },
        { "808 saturée", { {Decay,1.5f},{Sustain,0.1f},{Punch,12},{PunchTime,0.03f},{Drive,0.85f},{Tone,0.6f},{Click,0.35f},{Cutoff,7000} } },
        { "808 courte (boom bap)", { {Decay,0.45f},{Sustain,0},{Punch,6},{PunchTime,0.03f},{Drive,0.2f},{Tone,0.2f},{Click,0.4f},{Cutoff,6000} } },
        { "Sub profond", { {Decay,3.0f},{Sustain,0.6f},{Punch,3},{PunchTime,0.02f},{Drive,0.0f},{Tone,0.0f},{Click,0.05f},{Cutoff,3000} } },
    };
    return p;
}

} // namespace halfstar
