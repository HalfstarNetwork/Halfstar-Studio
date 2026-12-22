#include "Plugins.h"
#include <QJsonObject>
#include "Studio.h"
#include "core/Extensions.h"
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
            { "hasOptions", d.enabled && !d.options.isEmpty() },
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

QString PluginsController::titleOf(const QString& plugin) const {
    const auto* d = PluginManager::instance().find(plugin);
    return d ? d->friendlyName : plugin;
}

QVariantList PluginsController::options(const QString& plugin) const {
    QVariantList out;
    const auto* d = PluginManager::instance().find(plugin);
    if (!d || !d->enabled) return out;
    for (const auto& o : d->options)
        out << QVariantMap { { "id", o.id }, { "label", o.label }, { "hint", o.hint }, { "kind", o.kind }, { "choices", o.choices }, { "min", o.min }, { "max", o.max }, { "step", o.step },
                             { "suffix", o.suffix }, { "advanced", o.advanced }, { "value", pluginOption(plugin, o.id) } };
    return out;
}

QVariantList PluginsController::withOptions() const {
    QVariantList out;
    auto& pm = PluginManager::instance();
    for (const auto& d : pm.plugins())
        if (!d.options.isEmpty())
            out << QVariantMap { { "name", d.name }, { "title", d.friendlyName }, { "description", d.description }, { "icon", d.icon.isEmpty() ? QStringLiteral("plugin") : d.icon },
                                 { "enabled", d.enabled }, { "wanted", pm.isEnabledSetting(d.name) } };
    return out;
}

void PluginsController::setOption(const QString& plugin, const QString& id, const QVariant& value) {
    if (pluginOption(plugin, id) == value) return;
    setPluginOption(plugin, id, value);
    emit changed();
}

// "Actions" of descriptors: plugins without code can open their page or a file of theirs
void PluginsController::addDescriptorActions() {
    // Tabs of the plugins that are only files
    for (const auto& d : PluginManager::instance().plugins()) {
        if (!d.enabled) continue;
        for (const QJsonValue v : d.views) {
            const QJsonObject o = v.toObject();
            // inside the plugin, never elsewhere on the disk
            const QString file = QDir::cleanPath(d.dir + QLatin1Char('/') + o.value("File").toString());
            if (!file.startsWith(QDir::cleanPath(d.dir) + QLatin1Char('/')) || !QFileInfo::exists(file)) continue;
            PluginView view { d.name, QStringLiteral("tab"), file, nullptr, o.value("Title").toString(d.friendlyName), o.value("Icon").toString(QStringLiteral("plugin")), o.value("Tip").toString(d.description), o.value("Id").toString() };
            Extensions::get().views.push_back(view);
        }
    }
    for (const auto& d : PluginManager::instance().plugins()) {
        if (!d.enabled) continue;
        for (const auto& v : d.actions) {
            const QJsonObject o = v.toObject();
            const QString target = o["Open"].toString();
            const QString file = QDir::cleanPath(d.dir + QLatin1Char('/') + target);
            const bool page = target.startsWith(QStringLiteral("https://"));
            // nothing outside its own folder, and no program
            if (!page && (target.isEmpty() || !file.startsWith(QDir::cleanPath(d.dir) + QLatin1Char('/')) ||
                          !QStringList { "txt", "md", "pdf", "html", "png", "jpg", "jpeg" }.contains(QFileInfo(file).suffix().toLower()))) continue;
            const QUrl url = page ? QUrl(target) : QUrl::fromLocalFile(file);
            Extensions::get().actions.push_back({ d.name, o["Text"].toString(d.friendlyName), o["Icon"].toString(QStringLiteral("plugin")), o["Place"].toString(), o["Tip"].toString(), [url] { QDesktopServices::openUrl(url); } });
        }
    }
}

QVariantList PluginsController::actions(const QString& place) const {
    QVariantList out;
    const auto& list = Extensions::get().actions;
    for (int i = 0; i < list.size(); ++i)
        if (place.isEmpty() || list[i].place == place)
            out << QVariantMap { { "index", i }, { "text", list[i].text }, { "icon", list[i].icon }, { "tip", list[i].tip.isEmpty() ? list[i].text : list[i].tip }, { "plugin", list[i].plugin } };
    return out;
}

QVariantList PluginsController::views(const QString& place) const {
    QVariantList out;
    for (const auto& v : Extensions::get().views)
        if (v.place == place)
            out << QVariantMap { { "file", QDir::isAbsolutePath(v.file) ? QUrl::fromLocalFile(v.file).toString() : QStringLiteral("qrc:/qml/") + v.file },
                                 { "controller", QVariant::fromValue(v.controller) }, { "key", v.key() }, { "title", v.title }, { "icon", v.icon }, { "tip", v.tip } };
    return out;
}

void PluginsController::run(int index) {
    const auto& list = Extensions::get().actions;
    if (index >= 0 && index < list.size() && list[index].run) list[index].run();
}

QVariantList PluginsController::menu() const {
    QVariantList out;
    const auto& list = Extensions::get().actions;
    for (int i = 0; i < list.size(); ++i) out << QVariantMap { { "text", list[i].text }, { "plugin", QString() }, { "action", i } };
    for (const auto& d : PluginManager::instance().plugins())
        if (d.enabled && !d.options.isEmpty()) out << QVariantMap { { "text", d.friendlyName + QStringLiteral(" options…") }, { "plugin", d.name }, { "action", -1 } };
    return out;
}

} // namespace halfstar
