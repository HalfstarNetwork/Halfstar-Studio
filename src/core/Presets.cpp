#include "Presets.h"
#include "App.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>

namespace halfstar::presets {

QString kindFor(InstrumentType t) { return instrumentName(t); }
QString kindFor(EffectType t) { return effectName(t); }

QString folder(const QString& kind) {
    const QString d = App::userDir() + QStringLiteral("/Presets/") + kind;
    QDir().mkpath(d);
    return d;
}

static QStringList favorites() { return QSettings().value("presets/favorites").toStringList(); }
static QString favKey(const QString& kind, const QString& name) { return kind + QLatin1Char('/') + name; }

static QList<Preset> factory(const QString& kind) {
    QList<Preset> l;
    auto add = [&](const QString& name, std::vector<std::pair<int, float>> v) {
        Preset p; p.kind = kind; p.name = name; p.factory = true; p.values = std::move(v);
        l.append(p);
    };
    if (kind == instrumentName(InstrumentType::Synth))
        for (auto& s : synthPresets()) add(s.name, s.values);
    else if (kind == instrumentName(InstrumentType::Bass808))
        for (auto& s : b808Presets()) add(s.name, s.values);
    else if (kind == instrumentName(InstrumentType::Sampler)) {
        using namespace SamplerP;
        add(QStringLiteral("One-shot drum"), { { OneShot, 1 }, { Attack, 0.001f }, { Sustain, 1 }, { Release, 0.08f }, { CutItself, 0 } });
        add(QStringLiteral("Hi-hat (cut itself)"), { { OneShot, 1 }, { CutItself, 1 }, { Release, 0.03f } });
        add(QStringLiteral("Melodic sample"), { { OneShot, 0 }, { Attack, 0.005f }, { Decay, 0.6f }, { Sustain, 0.85f }, { Release, 0.4f } });
        add(QStringLiteral("Reverse swell"), { { Reverse, 1 }, { OneShot, 1 }, { Attack, 0.2f } });
    } else if (kind == effectName(EffectType::EQ)) {
        using namespace EqP;
        add(QStringLiteral("Vocal clarity"), { { LowCut, 90 }, { LowGain, -2 }, { MidGain, -2 }, { MidFreq, 350 }, { HighGain, 3 }, { HighFreq, 9000 } });
        add(QStringLiteral("Clean low end"), { { LowCut, 35 }, { MidGain, -3 }, { MidFreq, 250 }, { MidQ, 1.2f } });
        add(QStringLiteral("Telephone"), { { LowCut, 400 }, { HighCut, 3200 }, { MidGain, 6 }, { MidFreq, 1500 } });
    } else if (kind == effectName(EffectType::Compressor)) {
        using namespace CompP;
        add(QStringLiteral("Vocal leveler"), { { Threshold, -20 }, { Ratio, 3 }, { Attack, 5 }, { Release, 120 }, { Makeup, 4 } });
        add(QStringLiteral("Drum glue"), { { Threshold, -14 }, { Ratio, 2 }, { Attack, 20 }, { Release, 150 }, { Makeup, 2 } });
        add(QStringLiteral("808 sidechain (track 1)"), { { Threshold, -26 }, { Ratio, 8 }, { Attack, 0.5f }, { Release, 90 }, { Sidechain, 1 } });
    } else if (kind == effectName(EffectType::Reverb)) {
        using namespace RevP;
        add(QStringLiteral("Small room"), { { Size, 0.35f }, { Damping, 0.6f }, { PreDelay, 5 }, { Mix, 0.18f } });
        add(QStringLiteral("Vocal plate"), { { Size, 0.62f }, { Damping, 0.35f }, { PreDelay, 25 }, { LowCut, 250 }, { Mix, 0.22f } });
        add(QStringLiteral("Big hall"), { { Size, 0.9f }, { Damping, 0.4f }, { PreDelay, 40 }, { Mix, 0.35f } });
    } else if (kind == effectName(EffectType::Delay)) {
        using namespace DelP;
        add(QStringLiteral("Vocal throw"), { { Time, 1 }, { Feedback, 0.45f }, { PingPong, 1 }, { Tone, 4000 }, { Mix, 0.3f } });
        add(QStringLiteral("Slapback"), { { Time, 3 }, { Feedback, 0.1f }, { PingPong, 0 }, { Mix, 0.2f } });
    } else if (kind == effectName(EffectType::Saturation)) {
        using namespace SatP;
        add(QStringLiteral("Warm tape"), { { Drive, 0.25f }, { Type, 2 }, { Tone, 12000 }, { Mix, 0.8f } });
        add(QStringLiteral("808 grit"), { { Drive, 0.55f }, { Type, 0 }, { Tone, 8000 }, { Output, -3 } });
        add(QStringLiteral("Lo-fi crush"), { { Drive, 0.5f }, { Type, 3 }, { Tone, 6000 }, { Mix, 0.6f } });
    } else if (kind == effectName(EffectType::Limiter)) {
        using namespace LimP;
        add(QStringLiteral("Safe master"), { { Gain, 2 }, { Ceiling, -1 }, { Release, 80 } });
        add(QStringLiteral("Loud master"), { { Gain, 7 }, { Ceiling, -0.3f }, { Release, 40 } });
    }
    return l;
}

QList<Preset> list(const QString& kind) {
    QList<Preset> all = factory(kind);
    QDir dir(folder(kind));
    for (const QFileInfo& fi : dir.entryInfoList({ QStringLiteral("*.hspreset") }, QDir::Files, QDir::Name)) {
        QFile f(fi.absoluteFilePath());
        if (!f.open(QIODevice::ReadOnly)) continue;
        const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
        Preset p;
        p.kind = kind;
        p.name = fi.completeBaseName();
        p.path = fi.absoluteFilePath();
        const QJsonArray a = o["params"].toArray();
        for (int i = 0; i < a.size(); ++i) p.values.push_back({ i, float(a[i].toDouble()) });
        all.append(p);
    }
    const QStringList favs = favorites();
    for (auto& p : all) p.favorite = favs.contains(favKey(p.kind, p.name));
    std::stable_sort(all.begin(), all.end(), [](const Preset& a, const Preset& b) { return a.favorite && !b.favorite; });
    return all;
}

bool save(const QString& kind, const QString& name, const std::vector<float>& params, QString* error) {
    QString clean = name.trimmed();
    clean.replace(QRegularExpression(QStringLiteral("[\\\\/:*?\"<>|]")), QStringLiteral("_"));
    if (clean.isEmpty()) { if (error) *error = QStringLiteral("Give the preset a name."); return false; }
    QJsonArray a;
    for (float v : params) a.append(double(v));
    QJsonObject o { { "format", "halfstar-preset" }, { "kind", kind }, { "params", a } };
    QFile f(QDir(folder(kind)).filePath(clean + QStringLiteral(".hspreset")));
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) { if (error) *error = f.errorString(); return false; }
    f.write(QJsonDocument(o).toJson());
    return true;
}

bool remove(const Preset& p) {
    if (p.factory || p.path.isEmpty()) return false;
    setFavorite(p, false);
    return QFile::remove(p.path);
}

void setFavorite(const Preset& p, bool on) {
    QStringList favs = favorites();
    favs.removeAll(favKey(p.kind, p.name));
    if (on) favs.prepend(favKey(p.kind, p.name));
    QSettings().setValue("presets/favorites", favs);
}

void apply(const Preset& p, std::vector<float>& params) {
    for (auto& [idx, v] : p.values)
        if (idx >= 0 && idx < int(params.size())) params[size_t(idx)] = v;
}

} // namespace halfstar::presets
