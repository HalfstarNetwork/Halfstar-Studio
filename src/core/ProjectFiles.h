#pragma once
// The files around a project: sounds that were moved or deleted, and the templates of the user
#include "Project.h"

#include <QHash>
#include <QString>
#include <QStringList>

namespace halfstar::files {

// Sounds of the project that are not where they were
QStringList missing(const Project& p);
// Looks for them by name in these folders and the ones inside: old path -> the file. When several
// have the right name, the one whose folders look the most like the old ones is taken. Takes a
// while in a large folder: never call it while holding the lock of the project
QHash<QString, QString> find(const QStringList& lost, const QStringList& folders);
// Finds them and corrects a project that is not playing; returns how many were found
int relink(Project& p, const QStringList& folders);
// Where sounds usually are: the folder of the project, the recordings, the sound packs
QStringList usualPlaces(const QString& projectPath);

// Templates of the user: <Music>/Halfstar Studio/Templates/<name>/<name>.hstudio, with their sounds
QString templatesDir();
bool saveTemplate(const Project& p, const QString& name, QString* error);
bool templateExists(const QString& name);
bool isUserTemplate(const QString& templateId);
bool trashTemplate(const QString& templateId, QString* error);
void loadUserTemplates();       // (again) into Extensions::templates, in the category "Yours"

} // namespace halfstar::files
