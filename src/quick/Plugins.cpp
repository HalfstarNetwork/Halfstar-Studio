#include "Plugins.h"
#include "Studio.h"
#include "core/PluginManager.h"

#include <QColor>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QUrl>

namespace halfstar {

static QString categoryTint(const QString& c) {
    if (c == QStringLiteral("Instruments")) return QStringLiteral("#ff5f8f");
    if (c == QStringLiteral("Effects")) return QStringLiteral("#9a6bff");
    if (c == QStringLiteral("Tools")) return QStringLiteral("#ffb72b");
    if (c == QStringLiteral("Content")) return QStringLiteral("#5fd0a0");
    return QStringLiteral("#8a8590");
}

static QString typeLabel(const PluginDescriptor& d) {
    if (d.type == QStringLiteral("VST3")) return QStringLiteral("VST3");
    if (d.type == QStringLiteral("Module")) return QStringLiteral("Module");
    if (d.provides.contains(QStringLiteral("sounds"))) return QStringLiteral("Sound library");
    if (d.provides.contains(QStringLiteral("presets"))) return QStringLiteral("Preset bank");
    return QStringLiteral("Content");
}

PluginsController::PluginsController(QObject* parent) : QObject(parent) {}

QStringList PluginsController::categories() const {
    QStringList cats = { QStringLiteral("All plugins") };
    for (const auto& p : PluginManager::instance().plugins())
        if (!cats.contains(p.category)) cats << p.category;
    cats << QStringLiteral("Installed by you");
    return cats;
}

bool PluginsController::restartRequired() const { return PluginManager::instance().restartRequired(); }

QVariantList PluginsController::plugins(const QString& cat, const QString& query) const {
    auto& pm = PluginManager::instance();
    const QString q = query.trimmed();
    QVariantList out;
    for (const auto& d : pm.plugins()) {
        if (cat == QStringLiteral("Installed by you") ? d.builtIn : (cat != QStringLiteral("All plugins") && d.category != cat)) continue;
        if (!q.isEmpty() && !d.friendlyName.contains(q, Qt::CaseInsensitive) && !d.description.contains(q, Qt::CaseInsensitive) &&
            !d.genres.join(' ').contains(q, Qt::CaseInsensitive))
            continue;
        QStringList extra;
        if (!d.genres.isEmpty() && d.genres != QStringList { QStringLiteral("All") }) extra << QStringLiteral("Genres: ") + d.genres.join(QStringLiteral(", "));
        if (!d.createdBy.isEmpty()) extra << QStringLiteral("By ") + d.createdBy;
        if (d.type == QStringLiteral("VST3") && !QFileInfo::exists(d.binaryPath())) extra << QStringLiteral("Binary missing");
        out << QVariantMap {
            { "name", d.name },
            { "title", d.friendlyName },
            { "initial", d.friendlyName.left(1).toUpper() },
            { "tint", categoryTint(d.category) },
            { "tintSoft", [&] { QColor c(categoryTint(d.category)); c.setAlpha(46); return c.name(QColor::HexArgb); }() },
            { "meta", QStringLiteral("%1 · %2%3").arg(typeLabel(d), d.version.isEmpty() ? QStringLiteral("—") : d.version,
                                                       d.builtIn ? QStringLiteral(" · Built-in") : QString()) },
            { "description", d.description },
            { "extra", extra.join(QStringLiteral("   ·   ")) },
            { "enabled", pm.isEnabledSetting(d.name) },
            { "dir", d.dir },
        };
    }
    return out;
}

void PluginsController::setEnabled(const QString& name, bool on) {
    PluginManager::instance().setEnabled(name, on);
    emit changed();
}

void PluginsController::openFolder(const QString& dir) { QDesktopServices::openUrl(QUrl::fromLocalFile(dir)); }

void PluginsController::openUserFolder() {
    QDir().mkpath(PluginManager::userPluginsDir());
    QDesktopServices::openUrl(QUrl::fromLocalFile(PluginManager::userPluginsDir()));
}

void PluginsController::restart() {
    if (auto* studio = qobject_cast<Studio*>(parent()); studio && !studio->maybeSave()) return;
    QProcess::startDetached(QCoreApplication::applicationFilePath(), {});
    QCoreApplication::quit();
}

} // namespace halfstar
