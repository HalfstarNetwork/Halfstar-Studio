#include "Chains.h"
#include "App.h"
#include "PluginManager.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>

namespace halfstar::chains {

static const QString kSuffix = QStringLiteral(".hschain");

static QString folder() {
    const QString d = App::userDir() + QStringLiteral("/Effect chains");
    QDir().mkpath(d);
    return d;
}
static QString fileFor(const QString& name) {
    QString clean = name.trimmed();
    clean.replace(QRegularExpression(QStringLiteral("[\\\\/:*?\"<>|]")), QStringLiteral("_"));
    return clean.isEmpty() ? QString() : QDir(folder()).filePath(clean + kSuffix);
}

static QJsonObject read(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    return o["format"].toString() == QStringLiteral("halfstar-chain") ? o : QJsonObject();
}

QList<Chain> list() {
    QList<Chain> out;
    const auto scan = [&](const QString& dir, bool factory) {
        for (const QFileInfo& fi : QDir(dir).entryInfoList({ QLatin1Char('*') + kSuffix }, QDir::Files, QDir::Name)) {
            const QJsonObject o = read(fi.absoluteFilePath());
            if (o.isEmpty()) continue;
            out.push_back({ o["name"].toString(fi.completeBaseName()), factory ? o["type"].toString(QStringLiteral("Other")) : QStringLiteral("My chains"), fi.absoluteFilePath(), factory });
        }
    };
    for (const auto* p : PluginManager::instance().providers(QStringLiteral("presets"))) scan(p->contentDir(QStringLiteral("Chains")), true);
    scan(folder(), false);
    return out;
}

QJsonObject toJson(const std::vector<EffectSlot>& effects, const QString& name) {
    QJsonArray list;
    for (const EffectSlot& e : effects) {
        QJsonObject o;
        if (e.type == EffectType::Vst3) {
            o["plugin"] = e.pluginPath;
            o["pluginName"] = e.pluginName;
            o["pluginState"] = QString::fromLatin1(e.pluginState.toBase64());
        } else {
            // By name: a chain still means the same when an effect gets new settings
            o["effect"] = nativeProvides(e.type).section(QLatin1Char(':'), 1);
            QJsonObject values;
            const auto& infos = effectParams(e.type);
            for (size_t i = 0; i < infos.size() && i < e.params.size(); ++i) values[infos[i].name] = double(e.params[i]);
            // the number of a track means nothing in another project
            if (const int i = sidechainParam(e.type); i >= 0 && i < int(infos.size())) values.remove(infos[size_t(i)].name);
            o["values"] = values;
            if (!e.file.isEmpty()) o["file"] = e.file;      // a sound of this computer
        }
        if (e.bypass) o["bypass"] = true;
        list.append(o);
    }
    return { { "format", "halfstar-chain" }, { "name", name }, { "effects", list } };
}

std::vector<EffectSlot> fromJson(const QJsonObject& o, QStringList* missing) {
    std::vector<EffectSlot> out;
    for (const auto& v : o["effects"].toArray()) {
        const QJsonObject j = v.toObject();
        EffectSlot e;
        e.bypass = j["bypass"].toBool();
        if (j.contains("plugin")) {
            e.type = EffectType::Vst3;
            e.pluginPath = j["plugin"].toString();
            e.pluginName = j["pluginName"].toString();
            e.pluginState = QByteArray::fromBase64(j["pluginState"].toString().toLatin1());
            if (!QFileInfo::exists(e.pluginPath)) { if (missing) *missing << e.pluginName; continue; }
        } else {
            const QString feature = QStringLiteral("effect:") + j["effect"].toString();
            e.type = effectForFeature(feature);
            const auto& infos = effectParams(e.type);
            if (infos.empty() || PluginManager::instance().nativeBundle(feature).isEmpty()) { if (missing) *missing << j["effect"].toString(); continue; }
            e.params = defaultValues(infos);
            const QJsonObject values = j["values"].toObject();
            for (size_t i = 0; i < infos.size(); ++i)
                if (const auto x = values.constFind(infos[i].name); x != values.constEnd()) e.params[i] = infos[i].toValue(infos[i].toNorm(float(x->toDouble())));
        }
        if (const QString file = j["file"].toString(); QFileInfo::exists(file)) e.file = file;
        out.push_back(std::move(e));
    }
    return out;
}

std::vector<EffectSlot> load(const Chain& c, QStringList* missing) { return fromJson(read(c.path), missing); }

bool exists(const QString& name) { const QString f = fileFor(name); return !f.isEmpty() && QFileInfo::exists(f); }

bool save(const QString& name, const std::vector<EffectSlot>& effects, QString* error) {
    const QString path = fileFor(name);
    if (path.isEmpty()) { if (error) *error = QStringLiteral("Give the chain a name."); return false; }
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(QJsonDocument(toJson(effects, name.trimmed())).toJson()) < 0 || !f.commit()) {
        if (error) *error = f.errorString();
        return false;
    }
    return true;
}

bool remove(const Chain& c) { return !c.factory && QFile::moveToTrash(c.path); }

int apply(Project& p, int track, std::vector<EffectSlot> effects, bool replace) {
    Track* t = p.track(track);
    if (!t) return 0;
    if (replace) t->effects.clear();
    int added = 0;
    for (EffectSlot& e : effects) {
        if (t->effects.size() >= size_t(MAX_EFFECTS_PER_TRACK)) break;
        e.uid = p.newId();
        tuneToProject(e, p);
        t->effects.push_back(std::move(e));
        ++added;
    }
    if (replace) p.pruneLinks();        // macros and LFOs of the effects that left
    ++p.structureVersion;
    return added;
}

void tuneToProject(EffectSlot& e, const Project& p) {
    if (e.type != EffectType::PitchCorrect || e.params.size() <= PitchP::Scale) return;
    e.params[PitchP::Key] = float(p.scaleRoot);
    switch (p.scale) {
    case ScaleType::Major: e.params[PitchP::Scale] = 1; break;
    case ScaleType::Minor: e.params[PitchP::Scale] = 2; break;
    case ScaleType::HarmonicMinor: e.params[PitchP::Scale] = 3; break;
    case ScaleType::MinorPentatonic: e.params[PitchP::Scale] = 5; break;
    case ScaleType::Dorian: e.params[PitchP::Scale] = 6; break;
    case ScaleType::Phrygian: e.params[PitchP::Scale] = 7; break;
    default: e.params[PitchP::Scale] = 0; break;
    }
}

} // namespace halfstar::chains
