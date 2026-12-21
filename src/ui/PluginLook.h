#pragma once
// Icon and colour of an instrument or an effect, the same wherever it is shown. They come from
// its descriptor ("Icon", "Color"), or from its family ("MenuGroup").
#include <QList>
#include <QString>

namespace halfstar {

struct PluginDescriptor;

struct PluginLook {
    QString icon = QStringLiteral("plugin");
    QString color = QStringLiteral("#8d96a5");
    static PluginLook of(const PluginDescriptor& d);
    static PluginLook ofFeature(const QString& feature);   // "effect:Reverb", "instrument:FM"
};

// Families of effects, in the order of a mix
struct EffectFamily { QString name, icon, color; };
const QList<EffectFamily>& effectFamilies();

} // namespace halfstar
