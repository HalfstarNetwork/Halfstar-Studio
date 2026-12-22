#include "Browser.h"
#include "core/App.h"
#include "core/OwnInstruments.h"
#include "core/PluginManager.h"
#include "ui/BrowserPanel.h"
#include "ui/PluginLook.h"
#include "ui/TrackActions.h"

#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <algorithm>
#include <QFileDialog>
#include <QFileInfo>
#include <QMap>
#include <QMessageBox>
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

static const QStringList kFiles = { "*.wav", "*.mp3", "*.flac", "*.ogg", "*.aif", "*.aiff", "*.sf2", "*.sf3", "*.sfz" };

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

static QString letter(int note) {
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return QLatin1String(names[(note % 12 + 12) % 12]);
}

static bool matches(const QString& text, const QString& search) {
    for (const QString& word : search.split(QLatin1Char(' '), Qt::SkipEmptyParts))
        if (!text.contains(word, Qt::CaseInsensitive)) return false;
    return true;
}

BrowserModel::BrowserModel(QObject* parent) : QAbstractListModel(parent) {
    m_match = QSettings().value("browser/match", true).toBool();
    setVolume(QSettings().value("browser/volume", 0.8).toDouble());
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
    // Every sound is listened to once, in the background
    auto& index = SoundIndex::get();
    connect(&index, &SoundIndex::changed, this, &BrowserModel::moreIsKnown);
    QStringList all;
    for (const auto& s : m_sounds) all << s.path;
    index.want(all);
    for (const QString& f : folders()) index.wantFolder(f);
    index.wantFolder(App::get().engine().recordingsDir());
    m_looking.setMaxThreadCount(1);
    m_filesTimer.setSingleShot(true);
    m_filesTimer.setInterval(400);      // files often come several at a time
    connect(&m_filesTimer, &QTimer::timeout, this, &BrowserModel::filesChanged);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] { m_filesTimer.start(); });
    lookAtFolders();
    connect(&App::get(), &App::projectChanged, this, &BrowserModel::updateKey);
    updateKey();
    // Start where the user was last time, otherwise with every library
    const QString last = QSettings().value("browser/lastPlace").toString();
    for (int i = 0; i < m_places.size(); ++i)
        if (!last.isEmpty() && m_places[i].toMap().value("path").toString() == last) { choosePlace(i); return; }
    choosePlace(0);
}

BrowserModel::~BrowserModel() {
    m_looking.clear();
    m_looking.waitForDone();
}

// ---------------------------------------------------------------------------
// Files that come and go
// ---------------------------------------------------------------------------
void BrowserModel::lookAtFolders() {
    QStringList all = folders();
    all.prepend(App::get().engine().recordingsDir());
    m_looking.clear();
    m_looking.start([this, all] {
        constexpr int kMost = 40000;        // as SoundIndex: it may be a whole disk
        QList<Sound> found;
        QSet<QString> seen;                 // a folder can be inside another one
        for (const QString& folder : all) {
            const QDir root(folder);
            const QString library = root.dirName();
            QDirIterator it(folder, kFiles, QDir::Files, QDirIterator::Subdirectories);
            for (int n = 0; it.hasNext() && n < kMost; ++n) {
                const QFileInfo fi(it.next());
                Sound s;
                s.path = fi.absoluteFilePath();
                if (seen.contains(s.path)) continue;
                seen.insert(s.path);
                s.name = fi.completeBaseName();
                s.library = library;
                s.text = library + QLatin1Char(' ') + root.relativeFilePath(s.path);
                found << s;
            }
        }
        std::sort(found.begin(), found.end(), [](const Sound& a, const Sound& b) { return a.name.compare(b.name, Qt::CaseInsensitive) < 0; });
        QMetaObject::invokeMethod(this, [this, found] {
            m_mine = found;
            if (m_root == kAll && isFlat()) replaceRows(this->found());
        }, Qt::QueuedConnection);
    });
}

// The folders on the screen, the recordings and the instruments that are made
void BrowserModel::watch() {
    QSet<QString> wanted { App::get().engine().recordingsDir(), QDir(own::folder()).exists() ? own::folder() : App::userDir() };
    if (!m_root.isEmpty() && !isVirtual(m_root)) wanted << m_root;
    for (const Row& r : m_rows) if (r.dir && r.expanded && !isVirtual(r.path)) wanted << r.path;
    const QStringList now = m_watcher.directories();
    QStringList gone, added;
    for (const QString& d : now) if (!wanted.contains(d)) gone << d;
    for (const QString& d : std::as_const(wanted)) if (!now.contains(d) && QFileInfo::exists(d)) added << d;
    if (!gone.isEmpty()) m_watcher.removePaths(gone);
    if (!added.isEmpty()) m_watcher.addPaths(added);
}

void BrowserModel::filesChanged() {
    lookAtFolders();
    buildInstruments();
    if (isFlat()) {
        if (!isVirtual(m_root)) replaceRows(found());
    } else {
        QSet<QString> open;
        for (const Row& r : std::as_const(m_rows)) if (r.expanded) open << r.path;
        replaceRows(tree(m_root, 0, open));
    }
    watch();
}

QList<BrowserModel::Row> BrowserModel::tree(const QString& path, int depth, const QSet<QString>& open) const {
    QList<Row> out;
    for (Row r : listDir(path, depth)) {
        r.expanded = r.dir && open.contains(r.path);
        out << r;
        if (r.expanded) out << tree(r.path, depth + 1, open);
    }
    return out;
}

// Only what is different changes: the list stays where it was scrolled
void BrowserModel::replaceRows(const QList<Row>& now) {
    const auto same = [](const Row& a, const Row& b) { return a.path == b.path && a.depth == b.depth && a.expanded == b.expanded; };
    qsizetype first = 0, last = 0;
    while (first < now.size() && first < m_rows.size() && same(now[first], m_rows[first])) ++first;
    while (last < now.size() - first && last < m_rows.size() - first && same(now[now.size() - 1 - last], m_rows[m_rows.size() - 1 - last])) ++last;
    if (const qsizetype end = m_rows.size() - last; end > first) {
        beginRemoveRows({}, int(first), int(end) - 1);
        m_rows.erase(m_rows.begin() + first, m_rows.begin() + end);
        endRemoveRows();
    }
    if (const qsizetype end = now.size() - last; end > first) {
        beginInsertRows({}, int(first), int(end) - 1);
        for (qsizetype i = first; i < end; ++i) m_rows.insert(i, now[i]);
        endInsertRows();
    }
}

void BrowserModel::indexSounds() {
    for (const auto* lib : PluginManager::instance().providers(QStringLiteral("sounds"))) {
        const QDir root(lib->contentDir(QStringLiteral("Sounds")));
        QDirIterator it(root.path(), kFiles, QDir::Files, QDirIterator::Subdirectories);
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
    add(QStringLiteral("All sounds"), kAll);
    add(QStringLiteral("★  Favourites"), kFavorites);
    header(QStringLiteral("Styles"));
    for (const QString& g : m_styles) add(g, kStyle + g);
    header(QStringLiteral("Folders"));
    add(QStringLiteral("My recordings"), App::get().engine().recordingsDir());
    add(QStringLiteral("Music"), QStandardPaths::writableLocation(QStandardPaths::MusicLocation));
    add(QStringLiteral("Downloads"), QStandardPaths::writableLocation(QStandardPaths::DownloadLocation));
    add(QStringLiteral("Documents"), QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation));
    add(QStringLiteral("Desktop"), QStandardPaths::writableLocation(QStandardPaths::DesktopLocation));
    for (const QString& f : folders()) m_places << QVariantMap { { "name", QFileInfo(f).fileName() }, { "path", f }, { "header", false }, { "removable", true } };
    m_places << QVariantMap { { "name", QStringLiteral("Add a folder…") }, { "path", QStringLiteral("?") }, { "header", false } };
    emit placesChanged();
}

QStringList BrowserModel::folders() const {
    QSettings s;
    // There was only one before
    if (!s.contains("browser/folders")) if (const QString one = s.value("browser/custom").toString(); !one.isEmpty()) return { one };
    return s.value("browser/folders").toStringList();
}

void BrowserModel::removeFolder(int index) {
    if (index < 0 || index >= m_places.size() || !m_places[index].toMap().value("removable").toBool()) return;
    const QString path = m_places[index].toMap().value("path").toString(), current = m_place >= 0 ? m_places[m_place].toMap().value("path").toString() : QString();
    QStringList l = folders();
    l.removeOne(path);
    QSettings().setValue("browser/folders", l);
    lookAtFolders();
    buildPlaces();
    for (int i = 0; i < m_places.size(); ++i)
        if (current != path && m_places[i].toMap().value("path").toString() == current) { m_place = i; emit placeChanged(); return; }
    choosePlace(0);
}

void BrowserModel::choosePlace(int index) {
    if (index < 0 || index >= m_places.size()) return;
    QString path = m_places[index].toMap().value("path").toString();
    if (path.isEmpty()) return;   // group header
    if (path == QStringLiteral("?")) {
        path = QFileDialog::getExistingDirectory(nullptr, QStringLiteral("Sample folder"));
        if (path.isEmpty()) { emit placeChanged(); return; }
        QStringList l = folders();
        if (!l.contains(path)) l << path;
        QSettings().setValue("browser/folders", l);
        SoundIndex::get().wantFolder(path);
        lookAtFolders();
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
        for (const QString& f : folders()) if (QFileInfo::exists(f)) out.push_back({ f, QFileInfo(f).fileName(), depth, true, false, {} });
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
    for (const QFileInfo& fi : d.entryInfoList(kFiles, QDir::Files, QDir::Name | QDir::IgnoreCase))
        out.push_back({ fi.absoluteFilePath(), fi.completeBaseName(), depth, false, false, {} });
    return out;
}

void BrowserModel::setRoot(const QString& path) {
    m_root = path;
    if (!m_similar.isEmpty()) { m_similar.clear(); emit filterChanged(); }
    refresh();
}

void BrowserModel::refresh() {
    beginResetModel();
    m_unknown.clear();
    const bool flat = isFlat();
    m_rows = flat ? found() : listDir(m_root, 0);
    if (!flat && m_more) { m_more = false; emit moreChanged(); }
    endResetModel();
    watch();
    SoundIndex::get().want(m_unknown, true);
}

// ---------------------------------------------------------------------------
// Search and filters
// ---------------------------------------------------------------------------
QList<BrowserModel::Row> BrowserModel::found() {
    constexpr int kMaxResults = 300;
    const QString search = m_search.trimmed();
    QList<Row> out;
    bool more = false;
    const auto finish = [&] {
        if (more != m_more) { m_more = more; emit moreChanged(); }
        return out;
    };
    if (!m_similar.isEmpty()) {
        QHash<QString, const Sound*> packs;
        QStringList among;
        for (const auto* list : { &m_sounds, &m_mine }) for (const auto& s : *list) if (!packs.contains(s.path)) { packs.insert(s.path, &s); among << s.path; }
        for (const QString& p : SoundIndex::get().similar(m_similar, among, 60)) {
            const Sound* s = packs.value(p);
            const QString name = s ? s->name : QFileInfo(p).completeBaseName();
            if (matches(s ? s->text : name, search) && passes(p)) out.push_back({ p, name, 0, false, false, s ? s->library : QFileInfo(p).dir().dirName() });
        }
        return finish();
    }
    if (isVirtual(m_root)) {
        // the packs, within the chosen style, then the folders of the user
        const QString genre = m_root.startsWith(kStyle) ? m_root.mid(kStyle.size()) : QString();
        const auto look = [&](const Sound& s) {
            if (!matches(s.text, search) || !passes(s.path)) return;
            if (out.size() >= kMaxResults) more = true;
            else out.push_back({ s.path, s.name, 0, false, false, s.library });
        };
        if (m_root == kFavorites) {
            QHash<QString, const Sound*> known;
            for (const auto* list : { &m_sounds, &m_mine }) for (const auto& s : *list) known.insert(s.path, &s);
            for (const QString& f : m_favorites) {      // they come from anywhere
                const QFileInfo fi(f);
                if (const Sound* s = known.value(f)) look(*s);
                else if (fi.exists()) look({ f, fi.completeBaseName(), {}, fi.dir().dirName(), fi.dir().dirName() + QLatin1Char(' ') + fi.fileName(), {} });
            }
            return finish();
        }
        for (const auto& s : m_sounds) if (more) break; else if (genre.isEmpty() || s.genres.contains(genre)) look(s);
        if (genre.isEmpty()) for (const auto& s : m_mine) if (more) break; else look(s);
        return finish();
    }
    // a folder of the computer, with its sub-folders (bounded: it may be a whole disk)
    QDirIterator it(m_root, kFiles, QDir::Files, QDirIterator::Subdirectories);
    QElapsedTimer clock;
    clock.start();
    while (it.hasNext() && !more) {
        if (out.size() >= kMaxResults || clock.elapsed() >= 400) { more = true; break; }
        const QFileInfo fi(it.next());
        if (matches(QDir(m_root).relativeFilePath(fi.absoluteFilePath()), search) && passes(fi.absoluteFilePath()))
            out.push_back({ fi.absoluteFilePath(), fi.completeBaseName(), 0, false, false, fi.dir().dirName() });
    }
    return finish();
}

bool BrowserModel::passes(const QString& path) {
    if (!m_kind && !m_inKey) return true;
    if (isBankItem(path)) return false;     // an instrument: neither a loop nor a single sound
    const auto info = SoundIndex::get().info(path);
    if (!info) { m_unknown << path; return false; }
    if (m_kind && info->loop != (m_kind == 1)) return false;
    if (!m_inKey) return true;
    const Project& p = App::get().project();
    return p.scale == ScaleType::None || analysis::fits(info->key, p.scaleRoot, p.scale);
}

// The list grows while it is looked at: rows are added in their place, nothing else moves
void BrowserModel::moreIsKnown() {
    emit pendingChanged();
    if (!m_unknown.isEmpty() || (!m_similar.isEmpty() && m_rows.isEmpty())) {
        m_unknown.clear();
        const QList<Row> now = found();
        qsizetype kept = 0;
        for (const Row& r : now) kept += kept < m_rows.size() && r.path == m_rows[kept].path;
        if (kept < m_rows.size()) { beginResetModel(); m_rows = now; endResetModel(); }     // files were removed meanwhile
        for (int i = 0; i < now.size(); ++i) {
            if (i < m_rows.size() && m_rows[i].path == now[i].path) continue;
            beginInsertRows({}, i, i);
            m_rows.insert(i, now[i]);
            endInsertRows();
        }
        SoundIndex::get().want(m_unknown, true);
    }
    if (!m_rows.isEmpty()) emit dataChanged(index(0), index(int(m_rows.size()) - 1), { DetailRole });
}

void BrowserModel::setKind(int k) {
    if (k == m_kind) return;
    m_kind = k;
    emit filterChanged();
    refresh();
}

void BrowserModel::setInKey(bool on) {
    if (on == m_inKey) return;
    m_inKey = on;
    emit filterChanged();
    refresh();
}

void BrowserModel::updateKey() {
    const Project& p = App::get().project();
    const QString key = p.scale == ScaleType::None ? QString() : letter(p.scaleRoot) + QLatin1Char(' ') + scaleName(p.scale);
    if (key == m_projectKey) return;
    m_projectKey = key;
    emit projectKeyChanged();
    if (!m_inKey) return;
    if (key.isEmpty()) setInKey(false);
    else refresh();
}

QString BrowserModel::similarTo() const { return m_similar.isEmpty() ? QString() : QFileInfo(m_similar).completeBaseName(); }

void BrowserModel::findSimilar(int row) {
    if (row < 0 || row >= m_rows.size() || m_rows[row].dir || isBankItem(m_rows[row].path)) return;
    m_similar = m_rows[row].path;
    m_kind = 0;
    m_inKey = false;
    m_search.clear();
    emit searchChanged();
    emit filterChanged();
    refresh();
    SoundIndex::get().want({ m_similar }, true);
}

void BrowserModel::closeSimilar() {
    m_similar.clear();
    emit filterChanged();
    refresh();
}

// ---------------------------------------------------------------------------
// Listening
// ---------------------------------------------------------------------------
void BrowserModel::setMatch(bool on) {
    if (on == m_match) return;
    m_match = on;
    QSettings().setValue("browser/match", on);
    emit listeningChanged();
}

void BrowserModel::setVolume(double v) {
    m_volume = std::clamp(v, 0.0, 1.0);
    QSettings().setValue("browser/volume", m_volume);
    App::get().engine().setPreviewVolume(float(m_volume));
    emit listeningChanged();
}

void BrowserModel::stop() { App::get().engine().stopPreview(); }

void BrowserModel::play(const QString& path) {
    if (!QSettings().value("browser/preview", true).toBool()) return;
    if (isBankItem(path)) { App::get().engine().previewBank(path); return; }
    double ratio = 1;
    float semitones = 0;
    const auto info = m_match ? SoundIndex::get().info(path) : std::nullopt;
    const bool loop = info && info->loop && info->bpm > 0;
    if (loop) {
        const Project& p = App::get().project();
        ratio = info->bpm / p.tempoAt(int(App::get().engine().positionTicks()));
        // Half or twice the speed is the same beat: the closest one sounds best
        while (ratio > 1.5) ratio /= 2;
        while (ratio < 0.67) ratio *= 2;
        if (p.scale != ScaleType::None && info->key.valid()) semitones = float(analysis::semitonesTo(info->key, p.scaleRoot, p.scale));
    }
    App::get().engine().previewSample(path, ratio, semitones, loop);
}

void BrowserModel::useOnTrack(int row) {
    if (row < 0 || row >= m_rows.size() || m_rows[row].dir) return;
    App::get().engine().stopPreview();
    dropOnTrack(App::get().selectedTrack(), m_rows[row].path);
}

void BrowserModel::showInFolder(int row) {
    if (row >= 0 && row < m_rows.size()) QDesktopServices::openUrl(QUrl::fromLocalFile(m_rows[row].dir ? m_rows[row].path : QFileInfo(m_rows[row].path).absolutePath()));
}

QString BrowserModel::detail(const Row& r) const {
    if (r.dir) return r.detail;
    const auto info = SoundIndex::get().info(r.path);
    QStringList l;
    if (info && info->loop) {
        if (info->bpm > 0 && SampleCache::bpmInName(r.path) <= 0) l << QString::number(std::round(info->bpm)) + QStringLiteral(" BPM");
        if (info->key.valid() && !analysis::keyInName(r.path).valid())
            l << letter(info->key.root) + (info->key.scale == ScaleType::Minor ? QStringLiteral("m") : QString());
    }
    if (!r.detail.isEmpty()) l << r.detail;
    return l.join(QStringLiteral(" · "));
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
    if (m_instrumentStyle.isEmpty() || m_instrumentStyle == kFavorites) {
        for (const QString& f : own::list()) {
            const bool favorite = m_favorites.contains(f);
            const QString name = QFileInfo(f).completeBaseName(), type = QStringLiteral("Your instruments");
            if ((m_instrumentStyle == kFavorites && !favorite) || !matches(name + QLatin1Char(' ') + type, m_search)) continue;
            list << QVariantMap { { "icon", "piano" }, { "color", "#3f9e8f" }, { "kind", "SFZ" }, { "name", name }, { "type", type }, { "favorite", favorite },
                                  { "file", f }, { "url", QUrl::fromLocalFile(f).toString() } };
        }
    }
    for (const auto& p : m_presets) {
        if (m_instrumentStyle == kFavorites ? !p.favorite
                                            : !m_instrumentStyle.isEmpty() && !p.genres.contains(m_instrumentStyle)) continue;
        const QString type = !p.factory ? QStringLiteral("Your presets") : p.type.isEmpty() ? QStringLiteral("Other") : p.type;
        const QString text = QStringList { p.name, p.kind, type, p.library, p.genres.join(QLatin1Char(' ')) }.join(QLatin1Char(' '));
        if (!matches(text, m_search)) continue;
        const PluginLook look = PluginLook::ofFeature(QStringLiteral("instrument:") + p.kind);
        list << QVariantMap { { "icon", look.icon }, { "color", look.color }, { "kind", p.kind }, { "name", p.name }, { "type", type }, { "library", p.library }, { "favorite", p.favorite } };
    }
    auto rank = [](const QVariant& v) {
        const QString t = v.toMap().value("type").toString();
        if (t == QStringLiteral("Your instruments")) return -2;
        if (t == QStringLiteral("Your presets")) return -1;
        const int i = int(order.indexOf(t));
        return i < 0 ? int(order.size()) : i;
    };
    std::stable_sort(list.begin(), list.end(), [&](const QVariant& a, const QVariant& b) {
        const int ra = rank(a), rb = rank(b);
        if (ra != rb) return ra < rb;
        return a.toMap().value("name").toString().compare(b.toMap().value("name").toString(), Qt::CaseInsensitive) < 0;
    });
    if (list == m_instruments) return;      // the list stays where it was scrolled
    m_instruments = list;
    emit instrumentsChanged();
}

void BrowserModel::setInstrumentStyle(const QString& s) {
    if (s == m_instrumentStyle) return;
    m_instrumentStyle = s;
    QSettings().setValue("browser/instrumentStyle", s);
    emit instrumentsChanged();      // the style itself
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

void BrowserModel::previewFile(const QString& file) { play(file); }

void BrowserModel::addFile(const QString& file, bool onSelectedTrack) {
    stop();
    dropOnTrack(onSelectedTrack ? App::get().selectedTrack() : 0, file);
}

void BrowserModel::toggleFileFavorite(const QString& file) {
    if (!m_favorites.removeOne(file)) m_favorites << file;
    QSettings().setValue("browser/favorites", m_favorites);
    if (m_root == kFavorites) refresh();
    buildInstruments();
}

void BrowserModel::showFile(const QString& file) { QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(file).absolutePath())); }

void BrowserModel::deleteOwnInstrument(const QString& file) {
    if (!own::list().contains(file)) return;
    const QString name = QFileInfo(file).completeBaseName();
    if (QMessageBox::question(nullptr, QStringLiteral("Delete an instrument"), QStringLiteral("Move “%1” and its sounds to the trash? Projects that use it will not find it any more.").arg(name)) != QMessageBox::Yes) return;
    stop();
    if (!QFile::moveToTrash(QFileInfo(file).absolutePath())) QMessageBox::warning(nullptr, QStringLiteral("Delete an instrument"), QStringLiteral("“%1” could not be moved to the trash.").arg(name));
    buildInstruments();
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
    watch();
}

void BrowserModel::activate(int row) {
    if (row < 0 || row >= m_rows.size()) return;
    if (m_rows[row].dir) { toggle(row); return; }
    play(m_rows[row].path);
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
    case DetailRole: return detail(r);
    case FavoriteRole: return !r.dir && m_favorites.contains(r.path);
    case UrlRole: return QUrl::fromLocalFile(r.path).toString();
    }
    return {};
}

QHash<int, QByteArray> BrowserModel::roleNames() const {
    return { { PathRole, "path" }, { NameRole, "name" }, { DepthRole, "depth" }, { IsDirRole, "isDir" },
             { ExpandedRole, "expanded" }, { UrlRole, "url" }, { DetailRole, "detail" }, { FavoriteRole, "favorite" } };
}

} // namespace halfstar
