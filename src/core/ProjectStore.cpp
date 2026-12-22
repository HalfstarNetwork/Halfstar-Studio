#include "ProjectStore.h"
#include "audio/SoundBank.h"
#include "ProjectFiles.h"
#include "Extensions.h"
#include "App.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>

namespace halfstar::ProjectStore {

QString ProjectInfo_keyLabel(int root, ScaleType s) {
    if (s == ScaleType::None) return QString();
    return noteName(root).chopped(1) + QLatin1Char(' ') + scaleName(s);
}

} // namespace halfstar::ProjectStore

namespace halfstar {

QString ProjectInfo::keyLabel() const { return ProjectStore::ProjectInfo_keyLabel(scaleRoot, scale); }

namespace ProjectStore {

QString projectsDir() { return App::projectsDir(); }

QString sanitize(const QString& name) {
    QString n = name.trimmed();
    n.replace(QRegularExpression(QStringLiteral("[\\\\/:*?\"<>|]")), QStringLiteral("_"));
    if (n.isEmpty()) n = QStringLiteral("Untitled");
    return n.left(80);
}

QString uniqueFolderName(const QString& name) {
    const QString base = sanitize(name);
    QString candidate = base;
    for (int i = 2; QFileInfo::exists(QDir(projectsDir()).filePath(candidate)); ++i)
        candidate = QStringLiteral("%1 %2").arg(base).arg(i);
    return candidate;
}

bool readInfo(const QString& path, ProjectInfo& out) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return false;
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    if (o["format"].toString() != QStringLiteral("halfstar-studio")) return false;
    QFileInfo fi(path);
    out.path = fi.absoluteFilePath();
    out.folder = fi.absolutePath();
    out.title = o["title"].toString(fi.completeBaseName());
    out.bpm = o["bpm"].toDouble();
    out.scaleRoot = o["scaleRoot"].toInt();
    out.scale = ScaleType(std::clamp(o["scale"].toInt(), 0, int(ScaleType::Count) - 1));
    out.tags.clear();
    for (auto t : o["tags"].toArray()) out.tags << t.toString();
    out.notes = o["notes"].toString();
    out.modified = fi.lastModified();
    out.created = QDateTime::fromString(o["createdAt"].toString(), Qt::ISODate);
    const QJsonArray pats = o["patterns"].toArray();
    out.color = pats.isEmpty() ? QColor("#ff5f8f") : QColor(pats.first().toObject()["color"].toString());
    const QFileInfo auto_(autosavePath(path));
    out.hasAutosave = auto_.exists() && auto_.lastModified() > fi.lastModified();
    return true;
}

QList<ProjectInfo> listProjects() {
    QList<ProjectInfo> list;
    QDir root(projectsDir());
    for (const QFileInfo& d : root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        QDir dir(d.absoluteFilePath());
        const QStringList files = dir.entryList({ QStringLiteral("*.hstudio") }, QDir::Files);
        // Prefer <Folder>.hstudio, ignore the autosave copy
        QString chosen;
        for (const QString& f : files) {
            if (f == QStringLiteral("Autosave.hstudio")) continue;
            if (chosen.isEmpty() || QFileInfo(f).completeBaseName() == d.fileName()) chosen = f;
        }
        if (chosen.isEmpty()) continue;
        ProjectInfo info;
        if (readInfo(dir.filePath(chosen), info)) list << info;
    }
    // Projects saved elsewhere but opened recently
    for (const QString& r : recent()) {
        bool known = false;
        for (auto& i : list) if (QFileInfo(i.path) == QFileInfo(r)) { known = true; break; }
        ProjectInfo info;
        if (!known && readInfo(r, info)) list << info;
    }
    std::sort(list.begin(), list.end(), [](auto& a, auto& b) { return a.modified > b.modified; });
    return list;
}

QString createProject(const QString& name, const QString& templateId, QString* error) {
    const QString folder = QDir(projectsDir()).filePath(uniqueFolderName(name));
    if (!QDir().mkpath(folder + QStringLiteral("/Audio"))) {
        if (error) *error = QStringLiteral("Could not create the project folder.");
        return {};
    }
    Project p;
    buildFromTemplate(p, templateId);
    if (files::isUserTemplate(templateId)) collectSamples(p, folder);   // the template may change or go
    p.title = QFileInfo(folder).fileName();
    p.createdAt = QDateTime::currentDateTime();
    const QString path = QDir(folder).filePath(p.title + QStringLiteral(".hstudio"));
    if (!p.save(path, error)) return {};
    addRecent(path);
    return path;
}

bool renameProject(const QString& path, const QString& newName, QString* newPath, QString* error) {
    QFileInfo fi(path);
    const QString name = sanitize(newName);
    Project p;
    if (!p.load(path, error)) return false;
    p.title = name;
    QString targetFolder = fi.absolutePath();
    // Rename the folder too when it is a standard project folder
    if (QFileInfo(fi.absolutePath()).fileName() == fi.completeBaseName()) {
        const QString parent = QFileInfo(fi.absolutePath()).absolutePath();
        const QString candidate = QDir(parent).filePath(name);
        if (candidate != fi.absolutePath()) {
            if (QFileInfo::exists(candidate)) { if (error) *error = QStringLiteral("A project with this name already exists."); return false; }
            if (!QDir().rename(fi.absolutePath(), candidate)) { if (error) *error = QStringLiteral("Could not rename the folder (is a file open?)."); return false; }
            targetFolder = candidate;
        }
    }
    const QString oldFile = QDir(targetFolder).filePath(fi.fileName());
    const QString newFile = QDir(targetFolder).filePath(name + QStringLiteral(".hstudio"));
    if (oldFile != newFile) QFile::rename(oldFile, newFile);
    // Re-save so the stored title (and relative paths) stay correct
    Project reloaded;
    if (reloaded.load(newFile, error)) { reloaded.title = name; reloaded.save(newFile, error); }
    removeRecent(path);
    addRecent(newFile);
    if (newPath) *newPath = newFile;
    return true;
}

static bool copyDir(const QString& from, const QString& to) {
    QDir().mkpath(to);
    QDirIterator it(from, QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString src = it.next();
        const QString rel = QDir(from).relativeFilePath(src);
        const QString dst = QDir(to).filePath(rel);
        if (QFileInfo(src).isDir()) QDir().mkpath(dst);
        else if (!QFile::copy(src, dst)) return false;
    }
    return true;
}

QString duplicateProject(const QString& path, QString* error) {
    QFileInfo fi(path);
    ProjectInfo info;
    readInfo(path, info);
    const QString name = uniqueFolderName(info.title + QStringLiteral(" copy"));
    const QString folder = QDir(projectsDir()).filePath(name);
    if (!copyDir(fi.absolutePath(), folder)) { if (error) *error = QStringLiteral("Could not copy the project."); return {}; }
    QFile::remove(QDir(folder).filePath(QStringLiteral("Autosave.hstudio")));
    QDir(QDir(folder).filePath(QStringLiteral("Versions"))).removeRecursively();
    const QString copied = QDir(folder).filePath(fi.fileName());
    const QString target = QDir(folder).filePath(name + QStringLiteral(".hstudio"));
    QFile::rename(copied, target);
    Project p;
    if (p.load(target, error)) { p.title = name; p.createdAt = QDateTime::currentDateTime(); p.save(target, error); }
    return target;
}

bool trashProject(const QString& path, QString* error) {
    QFileInfo fi(path);
    const bool ownFolder = QFileInfo(fi.absolutePath()).fileName() == fi.completeBaseName();
    const QString target = ownFolder ? fi.absolutePath() : path;
    if (!QFile::moveToTrash(target)) {
        if (error) *error = QStringLiteral("Could not move the project to the Recycle Bin.");
        return false;
    }
    removeRecent(path);
    return true;
}

bool updateInfo(const QString& path, const QString& title, const QStringList& tags, const QString& notes,
                double bpm, int root, ScaleType scale, QString* error, QString* newPath) {
    if (newPath) *newPath = path;
    Project p;
    if (!p.load(path, error)) return false;
    p.tags = tags;
    p.notes = notes;
    p.bpm = bpm;
    p.scaleRoot = root;
    p.scale = scale;
    if (!p.save(path, error)) return false;
    if (title != p.title) return renameProject(path, title, newPath, error);
    return true;
}

QStringList recent() {
    QStringList r = QSettings().value("project/recent").toStringList();
    r.erase(std::remove_if(r.begin(), r.end(), [](const QString& p) { return !QFileInfo::exists(p); }), r.end());
    return r;
}

void addRecent(const QString& path) {
    QStringList r = QSettings().value("project/recent").toStringList();
    r.removeAll(path);
    r.prepend(path);
    while (r.size() > 20) r.removeLast();
    QSettings().setValue("project/recent", r);
}

void removeRecent(const QString& path) {
    QStringList r = QSettings().value("project/recent").toStringList();
    r.removeAll(path);
    QSettings().setValue("project/recent", r);
}

QString autosavePath(const QString& projectPath) {
    return QDir(QFileInfo(projectPath).absolutePath()).filePath(QStringLiteral("Autosave.hstudio"));
}

QString untitledAutosavePath() {
    const QString d = App::userDir() + QStringLiteral("/Autosave");
    QDir().mkpath(d);
    return d + QStringLiteral("/Untitled.hstudio");
}

void snapshotVersion(const QString& projectPath) {
    if (!QFileInfo::exists(projectPath)) return;
    const QString dir = QDir(QFileInfo(projectPath).absolutePath()).filePath(QStringLiteral("Versions"));
    QDir().mkpath(dir);
    const QString stamp = QFileInfo(projectPath).lastModified().toString(QStringLiteral("yyyy-MM-dd HH-mm-ss"));
    QFile::copy(projectPath, QDir(dir).filePath(stamp + QStringLiteral(".hstudio")));
    // Prune the oldest versions
    const int keep = std::max(1, QSettings().value("project/maxVersions", 30).toInt());
    QFileInfoList files = QDir(dir).entryInfoList({ QStringLiteral("*.hstudio") }, QDir::Files, QDir::Time);
    for (int i = keep; i < files.size(); ++i) QFile::remove(files[i].absoluteFilePath());
}

QList<VersionInfo> versions(const QString& projectPath) {
    QList<VersionInfo> list;
    const QString dir = QDir(QFileInfo(projectPath).absolutePath()).filePath(QStringLiteral("Versions"));
    for (const QFileInfo& f : QDir(dir).entryInfoList({ QStringLiteral("*.hstudio") }, QDir::Files, QDir::Time))
        list.append({ f.absoluteFilePath(), f.lastModified() });
    return list;
}

static bool sameContent(const QString& a, const QString& b) {
    if (QFileInfo(a).size() != QFileInfo(b).size()) return false;
    QFile x(a), y(b);
    if (!x.open(QIODevice::ReadOnly) || !y.open(QIODevice::ReadOnly)) return false;
    while (!x.atEnd()) if (x.read(1 << 16) != y.read(1 << 16)) return false;
    return true;
}

int collectSamples(Project& p, const QString& projectFolder) {
    const QString audioDir = QDir(projectFolder).filePath(QStringLiteral("Audio"));
    QDir().mkpath(audioDir);
    const QString folder = QDir::cleanPath(projectFolder) + QLatin1Char('/');
    int count = 0;
    for (const QString& file : p.referencedFiles()) {
        if (QDir::cleanPath(file).startsWith(folder, Qt::CaseInsensitive)) continue; // already inside
        if (!QFileInfo::exists(file)) continue;
        // Hundreds of megabytes, or a file that needs its folder: they stay where they are
        if (soundbank::isBank(file)) continue;
        QString target = QDir(audioDir).filePath(QFileInfo(file).fileName());
        for (int i = 2; QFileInfo::exists(target); ++i) {
            if (sameContent(target, file)) break; // already collected
            target = QDir(audioDir).filePath(QStringLiteral("%1 %2.%3").arg(QFileInfo(file).completeBaseName()).arg(i).arg(QFileInfo(file).suffix()));
        }
        if (!QFileInfo::exists(target) && !QFile::copy(file, target)) continue;
        p.replaceFile(file, target);
        ++count;
    }
    return count;
}

} // namespace ProjectStore
} // namespace halfstar
