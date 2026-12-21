#include "Browser.h"
#include "core/App.h"
#include "core/PluginManager.h"
#include "ui/BrowserPanel.h"
#include "ui/TrackActions.h"
#include "vst/PluginHost.h"

#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <algorithm>
#include <QFileDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QMap>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>

namespace halfstar {

// Virtual folders of the tree. Real ones are plain paths.
//   styles:              every library, as folders
//   style:<genre>        categories of a genre, across libraries
//   cat:<genre>|<name>   the sounds of one of them
//   favorites:
static const QString kAll = QStringLiteral("styles:"), kStyle = QStringLiteral("style:"), kCategory = QStringLiteral("cat:"),
                     kFavorites = QStringLiteral("favorites:");

static bool isVirtual(const QString& path) {
    return path == kAll || path == kFavorites || path.startsWith(kStyle) || path.startsWith(kCategory);
}

// Category of a sound: its folder in the library, or a guess from its name for flat libraries.
// Neighbouring categories are merged, so a style shows a short list.
static QString categoryOf(const QString& folder, const QString& name) {
    static const QList<std::pair<QString, QString>> rules = {
        { "loop", "Loops" }, { "kick", "Kicks" }, { "snare", "Snares & claps" }, { "clap", "Snares & claps" }, { "rim", "Snares & claps" },
        { "snap", "Snares & claps" }, { "hat", "Hats & cymbals" }, { "ride", "Hats & cymbals" }, { "crash", "Hats & cymbals" },
        { "shaker", "Hats & cymbals" }, { "tambourine", "Hats & cymbals" }, { "808", "Bass" }, { "bass", "Bass" }, { "log drum", "Bass" },
        { "cowbell", "Cowbells" }, { "vocal", "Vocals" }, { "perc", "Percussion" }, { "tom", "Percussion" }, { "stab", "Synths & keys" },
        { "synth", "Synths & keys" }, { "keys", "Synths & keys" }, { "fx", "FX & textures" }, { "riser", "FX & textures" } };
    const QString text = (folder.isEmpty() ? name : folder).toLower();
    for (const auto& [word, category] : rules) if (text.contains(word)) return category;
    return folder.isEmpty() ? QStringLiteral("FX & textures") : folder;
}

static bool matches(const QString& text, const QString& search) {
    for (const QString& word : search.split(QLatin1Char(' '), Qt::SkipEmptyParts))
        if (!text.contains(word, Qt::CaseInsensitive)) return false;
    return true;
}

BrowserModel::BrowserModel(QObject* parent) : QAbstractListModel(parent) {
    m_favorites = QSettings().value("browser/favorites").toStringList();
    indexSounds();
    m_presets = presets::instrumentPresets();
    for (const auto& s : m_sounds) for (const QString& g : s.genres) if (!m_styles.contains(g)) m_styles << g;
    for (const auto& p : m_presets) for (const QString& g : p.genres) if (!m_styles.contains(g) && g != QStringLiteral("All")) m_styles << g;
    m_styles.sort(Qt::CaseInsensitive);
    m_instrumentStyle = QSettings().value("browser/instrumentStyle").toString();
    if (!m_styles.contains(m_instrumentStyle)) m_instrumentStyle.clear();
    buildInstruments();
    buildPlaces();
    buildPlugins({});
    // Start where the user was last time, otherwise with every library
    const QString last = QSettings().value("browser/lastPlace").toString();
    for (int i = 0; i < m_places.size(); ++i)
        if (!last.isEmpty() && m_places[i].toMap().value("path").toString() == last) { choosePlace(i); return; }
    choosePlace(0);
}

void BrowserModel::indexSounds() {
    for (const auto* lib : PluginManager::instance().providers(QStringLiteral("sounds"))) {
        const QDir root(lib->contentDir(QStringLiteral("Sounds")));
        QDirIterator it(root.path(), { "*.wav", "*.mp3", "*.flac", "*.ogg", "*.aif", "*.aiff" }, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QFileInfo fi(it.next());
            Sound s;
            s.path = fi.absoluteFilePath();
            s.name = fi.completeBaseName();
            const QString rel = root.relativeFilePath(s.path);
            s.category = categoryOf(rel.contains(QLatin1Char('/')) ? rel.section(QLatin1Char('/'), 0, 0) : QString(), s.name);
            s.library = lib->friendlyName;
            s.genres = lib->genres;
            s.text = QStringList { s.name, s.category, s.library, s.genres.join(QLatin1Char(' ')) }.join(QLatin1Char(' '));
            m_sounds << s;
        }
    }
    std::sort(m_sounds.begin(), m_sounds.end(), [](const Sound& a, const Sound& b) {
        const int c = a.name.compare(b.name, Qt::CaseInsensitive);
        return c ? c < 0 : a.library < b.library;
    });
}

void BrowserModel::buildPlaces() {
    m_places.clear();
    auto header = [this](const QString& name) { m_places << QVariantMap { { "name", name }, { "path", QString() }, { "header", true } }; };
    auto add = [this](const QString& name, const QString& path) {
        if (!path.isEmpty()) m_places << QVariantMap { { "name", name }, { "path", path }, { "header", false } };
    };
    add(QStringLiteral("All sound packs"), kAll);
    add(QStringLiteral("★  Favourites"), kFavorites);
    header(QStringLiteral("Styles"));
    for (const QString& g : m_styles) add(g, kStyle + g);
    header(QStringLiteral("Folders"));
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

void BrowserModel::setSearch(const QString& text) {
    if (text == m_search) return;
    m_search = text;
    emit searchChanged();
    refresh();
    buildInstruments();
    filterPlugins();
}

QList<BrowserModel::Row> BrowserModel::listDir(const QString& path, int depth) const {
    QList<Row> out;
    if (path == kAll) {
        // libraries grouped by kind, genre packs first
        QList<const PluginDescriptor*> libs = PluginManager::instance().providers(QStringLiteral("sounds"));
        std::stable_sort(libs.begin(), libs.end(), [](const PluginDescriptor* a, const PluginDescriptor* b) {
            const bool pa = a->soundCategory == QStringLiteral("Genre packs"), pb = b->soundCategory == QStringLiteral("Genre packs");
            return pa != pb ? pa : a->friendlyName.compare(b->friendlyName, Qt::CaseInsensitive) < 0;
        });
        for (const auto* lib : libs) out.push_back({ lib->contentDir(QStringLiteral("Sounds")), lib->friendlyName, depth, true, false, {} });
        return out;
    }
    if (path.startsWith(kStyle)) {
        const QString genre = path.mid(kStyle.size());
        QMap<QString, int> count;
        for (const auto& s : m_sounds) if (s.genres.contains(genre)) ++count[s.category];
        // the order of a beat maker, then anything else
        QStringList order = { "Loops", "Kicks", "Snares & claps", "Hats & cymbals", "Percussion", "Bass" };
        for (const QString& c : count.keys()) if (!order.contains(c)) order << c;
        for (const QString& c : order)
            if (count.contains(c)) out.push_back({ kCategory + genre + QLatin1Char('|') + c, c, depth, true, false, QString::number(count[c]) });
        return out;
    }
    if (path.startsWith(kCategory)) {
        const QString genre = path.mid(kCategory.size()).section(QLatin1Char('|'), 0, 0), category = path.section(QLatin1Char('|'), 1);
        for (const auto& s : m_sounds)
            if (s.category == category && s.genres.contains(genre)) out.push_back({ s.path, s.name, depth, false, false, s.library });
        return out;
    }
    if (path == kFavorites) {
        for (const QString& f : m_favorites)
            if (QFileInfo::exists(f)) out.push_back({ f, QFileInfo(f).completeBaseName(), depth, false, false, {} });
        return out;
    }
    QDir d(path);
    for (const QFileInfo& fi : d.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::IgnoreCase))
        out.push_back({ fi.absoluteFilePath(), fi.fileName(), depth, true, false, {} });
    for (const QFileInfo& fi : d.entryInfoList({ "*.wav", "*.mp3", "*.flac", "*.ogg", "*.aif", "*.aiff" }, QDir::Files, QDir::Name | QDir::IgnoreCase))
        out.push_back({ fi.absoluteFilePath(), fi.completeBaseName(), depth, false, false, {} });
    return out;
}

void BrowserModel::setRoot(const QString& path) {
    m_root = path;
    refresh();
}

void BrowserModel::refresh() {
    constexpr int kMaxResults = 300;
    beginResetModel();
    const QString search = m_search.trimmed();
    if (search.isEmpty()) {
        m_rows = listDir(m_root, 0);
    } else if (isVirtual(m_root)) {
        // the packs, within the chosen style
        m_rows.clear();
        const QString genre = m_root.startsWith(kStyle) ? m_root.mid(kStyle.size()) : QString();
        for (const auto& s : m_sounds) {
            if (m_rows.size() >= kMaxResults) break;
            if (!genre.isEmpty() && !s.genres.contains(genre)) continue;
            if (m_root == kFavorites && !m_favorites.contains(s.path)) continue;
            if (matches(s.text, search)) m_rows.push_back({ s.path, s.name, 0, false, false, s.library });
        }
    } else {
        // a folder of the computer, with its sub-folders (bounded: it may be a whole disk)
        m_rows.clear();
        QDirIterator it(m_root, { "*.wav", "*.mp3", "*.flac", "*.ogg", "*.aif", "*.aiff" }, QDir::Files, QDirIterator::Subdirectories);
        QElapsedTimer clock;
        clock.start();
        while (it.hasNext() && m_rows.size() < kMaxResults && clock.elapsed() < 400) {
            const QFileInfo fi(it.next());
            if (matches(QDir(m_root).relativeFilePath(fi.absoluteFilePath()), search))
                m_rows.push_back({ fi.absoluteFilePath(), fi.completeBaseName(), 0, false, false, fi.dir().dirName() });
        }
    }
    endResetModel();
}

void BrowserModel::toggleFavorite(int row) {
    if (row < 0 || row >= m_rows.size() || m_rows[row].dir) return;
    const QString path = m_rows[row].path;
    if (!m_favorites.removeOne(path)) m_favorites << path;
    QSettings().setValue("browser/favorites", m_favorites);
    if (m_root == kFavorites) refresh();
    else emit dataChanged(index(row), index(row), { FavoriteRole });
}

// ---------------------------------------------------------------------------
// Instrument presets
// ---------------------------------------------------------------------------
void BrowserModel::buildInstruments() {
    static const QStringList order = { "Bass", "Keys", "Pluck", "Lead", "Bell", "Pad", "Strings" };
    QVariantList list;
    for (const auto& p : m_presets) {
        if (m_instrumentStyle == kFavorites ? !p.favorite
                                            : !m_instrumentStyle.isEmpty() && !p.genres.contains(m_instrumentStyle)) continue;
        const QString type = !p.factory ? QStringLiteral("Your presets") : p.type.isEmpty() ? QStringLiteral("Other") : p.type;
        const QString text = QStringList { p.name, p.kind, type, p.library, p.genres.join(QLatin1Char(' ')) }.join(QLatin1Char(' '));
        if (!matches(text, m_search)) continue;
        list << QVariantMap { { "kind", p.kind }, { "name", p.name }, { "type", type }, { "library", p.library }, { "favorite", p.favorite } };
    }
    auto rank = [](const QVariant& v) {
        const QString t = v.toMap().value("type").toString();
        if (t == QStringLiteral("Your presets")) return -1;
        const int i = int(order.indexOf(t));
        return i < 0 ? int(order.size()) : i;
    };
    std::stable_sort(list.begin(), list.end(), [&](const QVariant& a, const QVariant& b) {
        const int ra = rank(a), rb = rank(b);
        if (ra != rb) return ra < rb;
        return a.toMap().value("name").toString().compare(b.toMap().value("name").toString(), Qt::CaseInsensitive) < 0;
    });
    m_instruments = list;
    emit instrumentsChanged();
}

void BrowserModel::setInstrumentStyle(const QString& s) {
    if (s == m_instrumentStyle) return;
    m_instrumentStyle = s;
    QSettings().setValue("browser/instrumentStyle", s);
    buildInstruments();
}

void BrowserModel::reloadInstruments() {
    m_presets = presets::instrumentPresets();
    buildInstruments();
}

void BrowserModel::previewInstrument(const QString& kind, const QString& name) {
    if (!QSettings().value("browser/preview", true).toBool()) return;
    const auto p = presets::find(kind, name);
    if (!p) return;
    const InstrumentType type = instrumentForFeature(QStringLiteral("instrument:") + kind);
    std::vector<float> values = defaultValues(instrumentParams(type));
    presets::apply(*p, values);
    App::get().engine().previewInstrument(type, values, p->type == QStringLiteral("Bass") ? 36 : 60);
}

void BrowserModel::addInstrument(const QString& kind, const QString& name) {
    App::get().engine().stopPreview();
    dropOnTrack(0, QStringLiteral("preset:%1|%2").arg(kind, name));
}

void BrowserModel::toggleInstrumentFavorite(const QString& kind, const QString& name) {
    if (const auto p = presets::find(kind, name)) presets::setFavorite(*p, !p->favorite);
    reloadInstruments();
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
    case DetailRole: return r.detail;
    case FavoriteRole: return !r.dir && m_favorites.contains(r.path);
    case UrlRole: return QUrl::fromLocalFile(r.path).toString();
    }
    return {};
}

QHash<int, QByteArray> BrowserModel::roleNames() const {
    return { { PathRole, "path" }, { NameRole, "name" }, { DepthRole, "depth" }, { IsDirRole, "isDir" },
             { ExpandedRole, "expanded" }, { UrlRole, "url" }, { DetailRole, "detail" }, { FavoriteRole, "favorite" } };
}

QString BrowserModel::pluginInfo() const {
    return PluginHost::available() ? QStringLiteral("Folders: %1").arg(PluginHost::searchPaths().join(", "))
                                   : QStringLiteral("VST3 support is disabled in this build.");
}

// Halfstar's own instruments and effects (VST3 plugins shipped in Plugins/), then the scanned ones
void BrowserModel::buildPlugins(const QVariantList& scanned) {
    m_allPlugins.clear();
    for (const auto& d : PluginManager::instance().plugins()) {
        if (d.type != QStringLiteral("VST3") || !d.enabled) continue;
        QString native;
        for (const QString& p : d.provides) if (p.startsWith(QStringLiteral("instrument:"))) native = p.mid(11);
        m_allPlugins << QVariantMap { { "name", d.friendlyName }, { "vendor", QStringLiteral("Halfstar") }, { "path", d.binaryPath() },
                                   { "instrument", d.category == QStringLiteral("Instruments") }, { "native", native },
                                   { "group", QStringLiteral("Included with Halfstar Studio") } };
    }
    // instruments first
    std::stable_sort(m_allPlugins.begin(), m_allPlugins.end(), [](const QVariant& a, const QVariant& b) {
        return a.toMap().value("instrument").toBool() > b.toMap().value("instrument").toBool();
    });
    m_allPlugins << scanned;
    filterPlugins();
}

void BrowserModel::filterPlugins() {
    m_plugins.clear();
    for (const QVariant& v : m_allPlugins) {
        const QVariantMap m = v.toMap();
        const QString kind = m.value("instrument").toBool() ? QStringLiteral(" instrument ") : QStringLiteral(" effect ");
        if (matches(m.value("name").toString() + kind + m.value("vendor").toString(), m_search)) m_plugins << v;
    }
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
    if (!native.isEmpty()) dropOnTrack(0, QStringLiteral("native:") + native);
    else BrowserPanel::addPluginChannel(m.value("path").toString(), m.value("name").toString());
}

} // namespace halfstar
