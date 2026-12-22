#pragma once
// A few bars kept for other songs: their clips, and the tracks that play them. In <Music>/Halfstar
// Studio/Ideas, each has a folder with its sounds and a recording to listen to. A file is a small project
#include "core/Project.h"

#include <QStringList>

namespace halfstar::ideas {

QString folder();
QStringList list();                     // the latest first
QString listenPath(const QString& name);
bool exists(const QString& name);
bool save(const Project& p, const QString& name, QString* error);      // the loop section
bool trash(const QString& name);
bool load(const QString& name, Project& into, QString* error);

// What is left of a song when only its loop section is kept: it begins at 0. false: nothing plays there
bool only(const Project& p, Project& out);
// Adds the bars at a place of a song, on tracks of their own. A song without any clip takes the tempo, the
// key and the time signature too. inKey: moved to the key of the song (`from` itself is moved). Returns the first track, 0 for none
int add(Project& p, Project& from, int at, bool inKey);

} // namespace halfstar::ideas
