#include "Presets.h"
#include "App.h"
#include "Extensions.h"
#include "PluginManager.h"
#include <QFileInfo>
#include <QRegularExpression>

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

// Parameter table of a preset kind ("Synth", "Reverb"...)
static const std::vector<ParamInfo>* paramsFor(const QString& kind) {
    for (auto t : { InstrumentType::Sampler, InstrumentType::Bass808, InstrumentType::Synth })
        if (instrumentName(t) == kind) return &instrumentParams(t);
    for (auto t : nativeInstruments()) if (instrumentName(t) == kind) return &instrumentParams(t);
    for (auto t : nativeEffects()) if (effectName(t) == kind) return &effectParams(t);
    for (int i = 0; i < int(EffectType::Count); ++i)
        if (effectName(EffectType(i)) == kind) return &effectParams(EffectType(i));
    for (const auto& t : Extensions::get().noteEffects) if (t.name == kind) return &t.params;
    return nullptr;
}

// Reads a .hspreset: "values" by parameter name (preset banks) or "params" (all values, in order)
static bool readPreset(const QString& path, const QString& kind, Preset& p) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return false;
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    if (o.isEmpty()) return false;
    p.kind = kind;
    p.name = o.value("name").toString(QFileInfo(path).completeBaseName());
    p.path = path;
    p.type = o.value("type").toString();
    const QJsonArray a = o["params"].toArray();
    for (int i = 0; i < a.size(); ++i) p.values.push_back({ i, float(a[i].toDouble()) });
    const QJsonObject named = o["values"].toObject();
    if (!named.isEmpty()) {
        const auto* infos = paramsFor(kind);
        if (!infos) return false;
        for (auto it = named.begin(); it != named.end(); ++it)
            for (size_t i = 0; i < infos->size(); ++i)
                if ((*infos)[i].name.compare(it.key(), Qt::CaseInsensitive) == 0) p.values.push_back({ int(i), float(it.value().toDouble()) });
    }
    return true;
}

static void scanFolder(const QString& dir, const QString& kind, const PluginDescriptor* from, QList<Preset>& out) {
    for (const QFileInfo& fi : QDir(dir).entryInfoList({ QStringLiteral("*.hspreset") }, QDir::Files, QDir::Name)) {
        Preset p;
        if (!readPreset(fi.absoluteFilePath(), kind, p)) continue;
        p.factory = from != nullptr;
        if (from) { p.library = from->friendlyName; p.genres = from->genres; }
        out.append(p);
    }
}

QList<Preset> list(const QString& kind) {
    QList<Preset> all;
    // Preset banks: enabled plugins providing "presets"
    for (const auto* plugin : PluginManager::instance().providers(QStringLiteral("presets")))
        scanFolder(plugin->contentDir(QStringLiteral("Presets/") + kind), kind, plugin, all);
    scanFolder(folder(kind), kind, nullptr, all);
    const QStringList favs = favorites();
    for (auto& p : all) p.favorite = favs.contains(favKey(p.kind, p.name));
    std::stable_sort(all.begin(), all.end(), [](const Preset& a, const Preset& b) { return a.favorite && !b.favorite; });
    return all;
}

QList<Preset> instrumentPresets() {
    QList<Preset> all;
    for (const InstrumentType t : nativeInstruments()) all << list(kindFor(t));
    return all;
}

bool save(const QString& kind, const QString& name, const std::vector<float>& params, QString* error) {
    QString clean = name.trimmed();
    clean.replace(QRegularExpression(QStringLiteral("[\\\\/:*?\"<>|]")), QStringLiteral("_"));
    if (clean.isEmpty()) { if (error) *error = QStringLiteral("Give the preset a name."); return false; }
    QJsonArray a;
    for (float v : params) a.append(double(v));
    QJsonObject o { { "format", "halfstar-preset" }, { "kind", kind }, { "name", clean }, { "params", a } };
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

std::optional<Preset> find(const QString& kind, const QString& name) {
    for (const auto& p : list(kind)) if (p.name.compare(name, Qt::CaseInsensitive) == 0) return p;
    return std::nullopt;
}

bool applyNamed(const QString& kind, const QString& name, std::vector<float>& params) {
    const auto p = find(kind, name);
    if (!p) return false;
    apply(*p, params);
    return true;
}

void apply(const Preset& p, std::vector<float>& params) {
    for (auto& [idx, v] : p.values)
        if (idx >= 0 && idx < int(params.size())) params[size_t(idx)] = v;
}

} // namespace halfstar::presets
