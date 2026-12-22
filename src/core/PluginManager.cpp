#include "PluginManager.h"
#include "App.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>

namespace halfstar {

QString PluginDescriptor::binaryPath() const {
    if (bundle.isEmpty()) return {};
    return QDir(dir).filePath(QStringLiteral("Binaries/") + bundle);
}

QString PluginDescriptor::contentDir(const QString& sub) const {
    QString d = QDir(dir).filePath(QStringLiteral("Content"));
    if (!sub.isEmpty()) d += QLatin1Char('/') + sub;
    return d;
}

PluginManager& PluginManager::instance() {
    static PluginManager m;
    if (!m.m_scanned) m.scan();
    return m;
}

QString PluginManager::appPluginsDir() {
    // Allows running tests against a build tree
    const QString env = qEnvironmentVariable("HALFSTAR_PLUGINS_DIR");
    if (!env.isEmpty()) return env;
    return QCoreApplication::applicationDirPath() + QStringLiteral("/Plugins");
}

QString PluginManager::userPluginsDir() { return App::userDir() + QStringLiteral("/Plugins"); }

static QStringList toList(const QJsonValue& v) {
    QStringList l;
    for (const auto& x : v.toArray()) l << x.toString();
    return l;
}

// What an update or a removal could not delete while the plugin was running
void PluginManager::tidy(const QString& root) {
    const QDir dir(root);
    for (const QString& folder : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString path = dir.filePath(folder);
        if (folder.endsWith(QLatin1String(kRemoved))) QDir(path).removeRecursively();
        if (!folder.endsWith(QLatin1String(kReplaced))) continue;
        const QString now = path.chopped(qsizetype(qstrlen(kReplaced)));
        // stopped in the middle of an update: the version before it is put back
        if (QFileInfo::exists(now)) QDir(path).removeRecursively();
        else QDir().rename(path, now);
    }
}

void PluginManager::scanRoot(const QString& root, bool builtIn) {
    QDirIterator it(root, { QStringLiteral("*.hsplugin") }, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = it.next();
        // Ignore descriptors shipped inside another plugin's files (e.g. a pack in Content/)
        const QStringList parts = QDir(root).relativeFilePath(path).split(QLatin1Char('/'));
        const QString& top = parts.first();
        if (parts.size() > 1 && (top.startsWith(QLatin1Char('.')) || top.endsWith(QLatin1String(kReplaced)) || top.endsWith(QLatin1String(kRemoved)) || top.endsWith(QStringLiteral(".old")))) continue;
        bool nested = false;
        for (int i = 1; i + 1 < parts.size(); ++i)
            nested |= parts[i] == QStringLiteral("Content") || parts[i] == QStringLiteral("Binaries");
        if (nested) continue;
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly)) continue;
        const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
        if (o.isEmpty()) continue;
        PluginDescriptor d;
        d.dir = QFileInfo(path).absolutePath();
        d.name = o.value("Name").toString(QFileInfo(path).completeBaseName());
        if (find(d.name)) continue; // the first one found wins (app before user folder)
        d.friendlyName = o.value("FriendlyName").toString(d.name);
        d.version = o.value("Version").toString();
        d.category = o.value("Category").toString(QStringLiteral("Other"));
        d.description = o.value("Description").toString();
        d.createdBy = o.value("CreatedBy").toString();
        d.type = o.value("Type").toString(QStringLiteral("Content"));
        d.bundle = o.value("Bundle").toString();
        d.provides = toList(o.value("Provides"));
        d.genres = toList(o.value("Genres"));
        d.menuGroup = o.value("MenuGroup").toString();
        d.defaultPreset = o.value("DefaultPreset").toString();
        d.options = parseOptions(o.value("Options").toArray());
        d.file = o.value("File").toObject();
        d.graph = o.value("Graph").toObject();
        d.views = o.value("Views").toArray();
        d.actions = o.value("Actions").toArray();
        d.icon = o.value("Icon").toString();
        d.color = o.value("Color").toString();
        d.soundCategory = o.value("SoundCategory").toString();
        // A view is a program: one that was added to this computer runs when its owner turned it on
        d.enabledByDefault = o.value("EnabledByDefault").toBool(true) && (builtIn || d.views.isEmpty());
        d.builtIn = builtIn;
        const QString key = QStringLiteral("plugins/enabled/") + d.name;
        const bool wanted = QSettings().value(key, d.enabledByDefault).toBool();
        d.enabled = wanted && (d.type != QStringLiteral("VST3") || QFileInfo::exists(d.binaryPath()));
        m_plugins.push_back(d);
    }
}

void PluginManager::scan() {
    m_scanned = true;
    m_plugins.clear();
    scanRoot(appPluginsDir(), true);
    tidy(userPluginsDir());
    scanRoot(userPluginsDir(), false);
    std::sort(m_plugins.begin(), m_plugins.end(), [](const PluginDescriptor& a, const PluginDescriptor& b) {
        if (a.category != b.category) return a.category < b.category;
        return a.friendlyName.compare(b.friendlyName, Qt::CaseInsensitive) < 0;
    });
}

const PluginDescriptor* PluginManager::find(const QString& name) const {
    for (const auto& p : m_plugins) if (p.name == name) return &p;
    return nullptr;
}

const PluginDescriptor* PluginManager::provider(const QString& feature) const {
    for (const auto& p : m_plugins) if (p.enabled && p.provides.contains(feature)) return &p;
    return nullptr;
}

QList<const PluginDescriptor*> PluginManager::providers(const QString& feature) const {
    QList<const PluginDescriptor*> l;
    for (const auto& p : m_plugins) if (p.enabled && p.provides.contains(feature)) l << &p;
    return l;
}

QString PluginManager::nativeBundle(const QString& feature) const {
    const auto* p = provider(feature);
    return p ? p->binaryPath() : QString();
}

QString PluginManager::defaultPreset(const QString& feature) const {
    const auto* p = provider(feature);
    return p ? p->defaultPreset : QString();
}

bool PluginManager::isEnabledSetting(const QString& name) const {
    QSettings s;
    const QString key = QStringLiteral("plugins/enabled/") + name;
    if (s.contains(key)) return s.value(key).toBool();
    for (const auto& p : m_plugins) if (p.name == name) return p.enabledByDefault;
    return true;
}

void PluginManager::setEnabled(const QString& name, bool on) {
    QSettings().setValue(QStringLiteral("plugins/enabled/") + name, on);
    for (const auto& p : m_plugins)
        if (p.name == name && p.enabled != on) m_restartRequired = true;
}

} // namespace halfstar
