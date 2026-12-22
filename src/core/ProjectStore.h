#pragma once
// Project library on disk. Each project lives in its own folder:
//   <Projects>/<Name>/<Name>.hstudio     the project
//   <Projects>/<Name>/Audio/             collected samples and recordings
//   <Projects>/<Name>/Versions/          previous saves (restorable)
//   <Projects>/<Name>/Autosave.hstudio   crash/autosave copy
#include "Project.h"
#include <QColor>
#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>

namespace halfstar {

struct ProjectInfo {
    QString path;       // .hstudio file
    QString folder;
    QString title;
    double bpm = 0;
    int scaleRoot = 0;
    ScaleType scale = ScaleType::None;
    QStringList tags;
    QString notes;
    QDateTime modified;
    QDateTime created;
    QColor color;
    bool hasAutosave = false; // autosave newer than the project
    QString keyLabel() const;
};

struct VersionInfo {
    QString path;
    QDateTime when;
};

namespace ProjectStore {

// Projects kept at the top of the list
QStringList pinned();
void setPinned(const QString& path, bool on);

QString projectsDir();
QList<ProjectInfo> listProjects();
bool readInfo(const QString& path, ProjectInfo& out);
QString uniqueFolderName(const QString& name);
QString sanitize(const QString& name);
// Creates <Projects>/<name>/<name>.hstudio from a template and returns its path
QString createProject(const QString& name, const QString& templateId, QString* error);
bool renameProject(const QString& path, const QString& newName, QString* newPath, QString* error);
QString duplicateProject(const QString& path, QString* error);
bool trashProject(const QString& path, QString* error);
// newPath: where the project is now, another title renames it
bool updateInfo(const QString& path, const QString& title, const QStringList& tags, const QString& notes,
                double bpm, int root, ScaleType scale, QString* error, QString* newPath = nullptr);

// Recent projects (most recent first)
QStringList recent();
void addRecent(const QString& path);
void removeRecent(const QString& path);

// Versions
QString autosavePath(const QString& projectPath);
QString untitledAutosavePath();
void snapshotVersion(const QString& projectPath);
QList<VersionInfo> versions(const QString& projectPath);

// Copies every external file used by the project into <folder>/Audio and
// rewrites the references. Returns the number of files collected.
int collectSamples(Project& p, const QString& projectFolder);

} // namespace ProjectStore
} // namespace halfstar
