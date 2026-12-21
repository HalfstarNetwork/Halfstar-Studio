#include "Browser.h"
#include "core/App.h"
#include "core/PluginManager.h"
#include "ui/BrowserPanel.h"
#include "ui/TrackActions.h"
#include "vst/PluginHost.h"

#include <QDir>
#include <algorithm>
#include <QFileDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QMap>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>

namespace halfstar {

BrowserModel::BrowserModel(QObject* parent) : QAbstractListModel(parent) {
    buildPlaces();
    buildPlugins({});
    // Start where the user was last time, otherwise in the first sound library
    const QString last = QSettings().value("browser/lastPlace").toString();
    for (int i = 0; i < m_places.size(); ++i)
        if (!last.isEmpty() && m_places[i].toMap().value("path").toString() == last) { choosePlace(i); return; }
    for (int i = 0; i < m_places.size(); ++i)
        if (!m_places[i].toMap().value("path").toString().isEmpty()) { choosePlace(i); break; }
}

void BrowserModel::buildPlaces() {
    m_places.clear();
    auto add = [this](const QString& name, const QString& path) {
        if (!path.isEmpty()) m_places << QVariantMap { { "name", name }, { "path", path }, { "header", false } };
    };
    // Sound libraries (content plugins), grouped by kind, with their genres
    QMap<QString, QList<const PluginDescriptor*>> groups;
    for (const auto* lib : PluginManager::instance().providers(QStringLiteral("sounds")))
        groups[lib->soundCategory.isEmpty() ? QStringLiteral("Sound libraries") : lib->soundCategory] << lib;
    for (auto it = groups.begin(); it != groups.end(); ++it) {
        m_places << QVariantMap { { "name", it.key() }, { "path", QString() }, { "header", true } };
        for (const auto* lib : it.value()) {
            const QString genres = lib->genres.mid(0, 3).join(QStringLiteral(", "));
            add(lib->friendlyName + (genres.isEmpty() ? QString() : QStringLiteral("  ·  ") + genres), lib->contentDir(QStringLiteral("Sounds")));
        }
    }
    m_places << QVariantMap { { "name", QStringLiteral("Folders") }, { "path", QString() }, { "header", true } };
    add(QStringLiteral("My recordings"), App::get().engine().recordingsDir());
    add(QStringLiteral("Music"), QStandardPaths::writableLocation(QStandardPaths::MusicLocation));
    add(QStringLiteral("Downloads"), QStandardPaths::writableLocation(QStandardPaths::DownloadLocation));
    add(QStringLiteral("Documents"), QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation));
    add(QStringLiteral("Desktop"), QStandardPaths::writableLocation(QStandardPaths::DesktopLocation));
    const QString custom = QSettings().value("browser/custom").toString();
    if (!custom.isEmpty()) add(QFileInfo(custom).fileName(), custom);
    m_places << QVariantMap { { "name", QStringLiteral("Choose a folder…") }, { "path", QStringLiteral("?") }, { "header", false } };
    emit placesChanged();
}

void BrowserModel::choosePlace(int index) {
    if (index < 0 || index >= m_places.size()) return;
    QString path = m_places[index].toMap().value("path").toString();
    if (path.isEmpty()) return;   // group header
    if (path == QStringLiteral("?")) {
        path = QFileDialog::getExistingDirectory(nullptr, QStringLiteral("Sample folder"));
        if (path.isEmpty()) { emit placeChanged(); return; }
        QSettings().setValue("browser/custom", path);
        buildPlaces();
        for (int i = 0; i < m_places.size(); ++i)
            if (m_places[i].toMap().value("path").toString() == path) index = i;
    }
    m_place = index;
    QSettings().setValue("browser/lastPlace", path);
    emit placeChanged();
    setRoot(path);
}

QList<BrowserModel::Row> BrowserModel::listDir(const QString& path, int depth) const {
    QList<Row> out;
    QDir d(path);
    for (const QFileInfo& fi : d.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::IgnoreCase))
        out.push_back({ fi.absoluteFilePath(), fi.fileName(), depth, true, false });
    for (const QFileInfo& fi : d.entryInfoList({ "*.wav", "*.mp3", "*.flac", "*.ogg", "*.aif", "*.aiff" }, QDir::Files, QDir::Name | QDir::IgnoreCase))
        out.push_back({ fi.absoluteFilePath(), fi.completeBaseName(), depth, false, false });
    return out;
}

void BrowserModel::setRoot(const QString& path) {
    beginResetModel();
    m_rows = listDir(path, 0);
    endResetModel();
}

void BrowserModel::toggle(int row) {
    if (row < 0 || row >= m_rows.size() || !m_rows[row].dir) return;
    Row& r = m_rows[row];
    if (r.expanded) {
        int end = row + 1;
        while (end < m_rows.size() && m_rows[end].depth > r.depth) ++end;
        if (end > row + 1) {
            beginRemoveRows({}, row + 1, end - 1);
            m_rows.erase(m_rows.begin() + row + 1, m_rows.begin() + end);
            endRemoveRows();
        }
        r.expanded = false;
    } else {
        const auto kids = listDir(r.path, r.depth + 1);
        r.expanded = true;
        if (!kids.isEmpty()) {
            beginInsertRows({}, row + 1, row + int(kids.size()));
            for (int i = 0; i < kids.size(); ++i) m_rows.insert(row + 1 + i, kids[i]);
            endInsertRows();
        }
    }
    emit dataChanged(index(row), index(row), { ExpandedRole });
}

void BrowserModel::activate(int row) {
    if (row < 0 || row >= m_rows.size()) return;
    if (m_rows[row].dir) { toggle(row); return; }
    if (QSettings().value("browser/preview", true).toBool()) App::get().engine().previewSample(m_rows[row].path);
}

void BrowserModel::addToProject(int row) {
    if (row < 0 || row >= m_rows.size() || m_rows[row].dir) return;
    BrowserPanel::addSampleChannel(m_rows[row].path);
}

QVariant BrowserModel::data(const QModelIndex& idx, int role) const {
    if (!idx.isValid() || idx.row() >= m_rows.size()) return {};
    const Row& r = m_rows[idx.row()];
    switch (role) {
    case PathRole: return r.path;
    case NameRole: case Qt::DisplayRole: return r.name;
    case DepthRole: return r.depth;
    case IsDirRole: return r.dir;
    case ExpandedRole: return r.expanded;
    case UrlRole: return QUrl::fromLocalFile(r.path).toString();
    }
    return {};
}

QHash<int, QByteArray> BrowserModel::roleNames() const {
    return { { PathRole, "path" }, { NameRole, "name" }, { DepthRole, "depth" }, { IsDirRole, "isDir" },
             { ExpandedRole, "expanded" }, { UrlRole, "url" } };
}

QString BrowserModel::pluginInfo() const {
    return PluginHost::available() ? QStringLiteral("Folders: %1").arg(PluginHost::searchPaths().join(", "))
                                   : QStringLiteral("VST3 support is disabled in this build.");
}

// Halfstar's own instruments and effects (VST3 plugins shipped in Plugins/), then the scanned ones
void BrowserModel::buildPlugins(const QVariantList& scanned) {
    m_plugins.clear();
    for (const auto& d : PluginManager::instance().plugins()) {
        if (d.type != QStringLiteral("VST3") || !d.enabled) continue;
        QString native;
        for (const QString& p : d.provides) if (p.startsWith(QStringLiteral("instrument:"))) native = p.mid(11);
        m_plugins << QVariantMap { { "name", d.friendlyName }, { "vendor", QStringLiteral("Halfstar") }, { "path", d.binaryPath() },
                                   { "instrument", d.category == QStringLiteral("Instruments") }, { "native", native },
                                   { "group", QStringLiteral("Included with Halfstar Studio") } };
    }
    // instruments first
    std::stable_sort(m_plugins.begin(), m_plugins.end(), [](const QVariant& a, const QVariant& b) {
        return a.toMap().value("instrument").toBool() > b.toMap().value("instrument").toBool();
    });
    m_plugins << scanned;
    emit pluginsChanged();
}

void BrowserModel::ensureScanned() { if (!m_scanned) scanPlugins(); }

void BrowserModel::scanPlugins() {
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    const auto list = PluginHost::scan();
    QGuiApplication::restoreOverrideCursor();
    const QString own = QDir(PluginManager::appPluginsDir()).absolutePath();
    QVariantList scanned;
    for (auto& d : list) {
        if (QDir(d.path).absolutePath().startsWith(own)) continue;   // already listed above
        scanned << QVariantMap { { "name", d.name }, { "vendor", d.vendor }, { "path", d.path }, { "instrument", d.instrument },
                                 { "native", QString() }, { "group", QStringLiteral("Installed on this computer") } };
    }
    m_scanned = true;
    buildPlugins(scanned);
}

void BrowserModel::addFolder() {
    const QString d = QFileDialog::getExistingDirectory(nullptr, QStringLiteral("Folder with VST3 plugins"));
    if (d.isEmpty()) return;
    QStringList folders = QSettings().value("vst3/folders").toStringList();
    if (!folders.contains(d)) folders << d;
    QSettings().setValue("vst3/folders", folders);
    scanPlugins();
}

void BrowserModel::addPlugin(int i) {
    if (i < 0 || i >= m_plugins.size()) return;
    const QVariantMap m = m_plugins[i].toMap();
    if (!m.value("instrument").toBool()) return;
    const QString native = m.value("native").toString();
    if (native == QStringLiteral("Synth")) addTrack(TrackKind::Instrument, InstrumentType::Synth, QStringLiteral("Synth"));
    else if (native == QStringLiteral("808")) addTrack(TrackKind::Instrument, InstrumentType::Bass808, QStringLiteral("808"));
    else BrowserPanel::addPluginChannel(m.value("path").toString(), m.value("name").toString());
}

} // namespace halfstar
