#include "PluginLook.h"
#include "core/PluginManager.h"

namespace halfstar {

const QList<EffectFamily>& effectFamilies() {
    static const QList<EffectFamily> list = {
        { "Tone", "eq", "#3fa67a" }, { "Dynamics", "compress", "#e2873a" }, { "Drive and character", "drive", "#d9534f" },
        { "Space", "reverb", "#8f66cc" }, { "Rhythm", "gate", "#d65c8b" } };
    return list;
}

PluginLook PluginLook::of(const PluginDescriptor& d) {
    PluginLook look;
    if (d.category == QStringLiteral("Instruments")) look = { QStringLiteral("piano"), QStringLiteral("#4a90d0") };
    else for (const auto& f : effectFamilies()) if (f.name == d.menuGroup) look = { f.icon, f.color };
    if (!d.icon.isEmpty()) look.icon = d.icon;
    if (!d.color.isEmpty()) look.color = d.color;
    return look;
}

PluginLook PluginLook::ofFeature(const QString& feature) {
    const auto* d = PluginManager::instance().provider(feature);
    return d ? of(*d) : PluginLook();
}

} // namespace halfstar
