#include "ProjectFiles.h"
#include "App.h"
#include "Extensions.h"
#include "PluginManager.h"
#include "ProjectStore.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <algorithm>

namespace halfstar::files {

QStringList missing(const Project& p) {
    QStringList l;
    for (const QString& f : p.referencedFiles()) if (!QFileInfo::exists(f)) l << f;
    return l;
}

// Folders in common, counted from the file: "a/Drums/Kick.wav" and "b/Drums/Kick.wav" have two parts
static int commonEnd(const QString& a, const QString& b) {
    const QStringList x = QDir::cleanPath(a).split(QLatin1Char('/')), y = QDir::cleanPath(b).split(QLatin1Char('/'));
    int n = 0;
    while (n < x.size() && n < y.size() && x[x.size() - 1 - n].compare(y[y.size() - 1 - n], Qt::CaseInsensitive) == 0) ++n;
    return n;
}

QHash<QString, QString> find(const QStringList& lost, const QStringList& folders) {
    if (lost.isEmpty()) return {};
    QHash<QString, QStringList> wanted;     // name of the file, in small letters -> lost paths
    for (const QString& f : lost) wanted[QFileInfo(f).fileName().toLower()] << f;
    QHash<QString, QString> best;           // lost path -> the closest file so far
    for (const QString& folder : folders) {
        if (folder.isEmpty()) continue;
        int seen = 0;
        QDirIterator it(folder, QDir::Files | QDir::Readable, QDirIterator::Subdirectories);
        while (it.hasNext() && ++seen < 500000) {   // a whole disk is slow, but ends
            const QString path = it.next();
            const auto w = wanted.constFind(it.fileName().toLower());
            if (w == wanted.constEnd()) continue;
            for (const QString& f : *w) if (!best.contains(f) || commonEnd(path, f) > commonEnd(best[f], f)) best[f] = path;
        }
    }
    return best;
}

int relink(Project& p, const QStringList& folders) {
    const auto found = find(missing(p), folders);
    for (auto it = found.constBegin(); it != found.constEnd(); ++it) p.replaceFile(it.key(), it.value());
    return int(found.size());
}

QStringList usualPlaces(const QString& projectPath) {
    QStringList l;
    if (!projectPath.isEmpty()) l << QFileInfo(projectPath).absolutePath();
    l << App::userDir() + QStringLiteral("/Recordings");
    for (const auto* d : PluginManager::instance().providers(QStringLiteral("sounds"))) l << d->contentDir(QStringLiteral("Sounds"));
    return l;
}

// ---------------------------------------------------------------------------
// Templates
// ---------------------------------------------------------------------------
static const QString kPrefix = QStringLiteral("user:");

QString templatesDir() { return App::userDir() + QStringLiteral("/Templates"); }
bool isUserTemplate(const QString& id) { return id.startsWith(kPrefix); }

static QString pathOf(const QString& name) {
    const QString safe = ProjectStore::sanitize(name);
    return QStringLiteral("%1/%2/%2.hstudio").arg(templatesDir(), safe);
}
bool templateExists(const QString& name) { return QFileInfo::exists(pathOf(name)); }

bool saveTemplate(const Project& p, const QString& name, QString* error) {
    const QString path = pathOf(name), folder = QFileInfo(path).absolutePath();
    if (!QDir().mkpath(folder)) { if (error) *error = QStringLiteral("Could not create the folder of the template."); return false; }
    Project copy;
    { auto g = p.lock(); copy.fromJson(p.toJson()); }
    copy.title = QFileInfo(path).completeBaseName();
    ProjectStore::collectSamples(copy, folder);
    return copy.save(path, error);
}

bool trashTemplate(const QString& id, QString* error) {
    // Never anything but a folder of ours
    const QString folder = QDir::cleanPath(QFileInfo(id.mid(kPrefix.size())).absolutePath());
    if (!isUserTemplate(id) || QFileInfo(folder).absolutePath() != QDir::cleanPath(templatesDir()) || !QFile::moveToTrash(folder)) {
        if (error) *error = QStringLiteral("Could not move the template to the Recycle Bin.");
        return false;
    }
    loadUserTemplates();
    return true;
}

void loadUserTemplates() {
    auto& list = Extensions::get().templates;
    list.erase(std::remove_if(list.begin(), list.end(), [](const ProjectTemplate& t) { return isUserTemplate(t.id); }), list.end());
    for (const QFileInfo& d : QDir(templatesDir()).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        const QString path = d.absoluteFilePath() + QLatin1Char('/') + d.fileName() + QStringLiteral(".hstudio");
        ProjectInfo info;
        if (!ProjectStore::readInfo(path, info)) continue;
        ProjectTemplate t;
        t.id = kPrefix + path;
        t.name = d.fileName();
        t.category = t.genre = QStringLiteral("Yours");
        t.bpm = int(info.bpm);
        t.description = QStringLiteral("%1 BPM").arg(info.bpm, 0, 'g', 5) + (info.keyLabel().isEmpty() ? QString() : QStringLiteral(" · ") + info.keyLabel());
        t.build = [path](Project& p) { if (!p.load(path)) p.clear(); };
        list.push_back(t);
    }
}

} // namespace halfstar::files
