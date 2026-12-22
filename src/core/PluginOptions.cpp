#include "PluginOptions.h"
#include "PluginManager.h"
#include "net/SecretStore.h"

#include <QJsonObject>
#include <QSettings>

namespace halfstar {

QList<PluginOption> parseOptions(const QJsonArray& list) {
    QList<PluginOption> out;
    for (const auto& v : list) {
        const QJsonObject o = v.toObject();
        PluginOption p;
        p.id = o["Id"].toString();
        p.label = o["Label"].toString(p.id);
        p.hint = o["Hint"].toString();
        p.kind = o["Kind"].toString(QStringLiteral("check"));
        for (const auto& c : o["Choices"].toArray()) p.choices << c.toString();
        p.def = o["Default"].toVariant();
        p.min = o["Min"].toDouble(0);
        p.max = o["Max"].toDouble(100);
        p.step = o["Step"].toDouble(1);
        p.suffix = o["Suffix"].toString();
        p.advanced = o["Advanced"].toBool();
        if (!p.id.isEmpty()) out << p;
    }
    return out;
}

static const PluginOption* find(const QString& plugin, const QString& id) {
    const auto* d = PluginManager::instance().find(plugin);
    if (d) for (const auto& o : d->options) if (o.id == id) return &o;
    return nullptr;
}
static QString key(const QString& plugin, const QString& id) { return QStringLiteral("plugins/options/%1/%2").arg(plugin, id); }

QVariant pluginOption(const QString& plugin, const QString& id) {
    const auto* o = find(plugin, id);
    if (o && o->kind == QStringLiteral("secret")) return SecretStore::read(key(plugin, id));
    const QVariant v = QSettings().value(key(plugin, id), o ? o->def : QVariant());
    if (!o) return v;
    // settings files store everything as text
    if (o->kind == QStringLiteral("check")) return v.toBool();
    if (o->kind == QStringLiteral("number")) return std::clamp(v.toDouble(), o->min, std::max(o->min, o->max));
    return v.toString();
}

void setPluginOption(const QString& plugin, const QString& id, const QVariant& value) {
    const auto* o = find(plugin, id);
    if (o && o->kind == QStringLiteral("secret")) SecretStore::write(key(plugin, id), value.toString());
    else QSettings().setValue(key(plugin, id), value);
}

} // namespace halfstar
