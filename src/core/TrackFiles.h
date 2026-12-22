#pragma once
// Tracks kept to be used in other songs: the instrument, its note effects, its effects, the LFOs that
// move them, its layers, and the buses it is sent to. In <Music>/Halfstar Studio/Tracks, each has a
// folder with its sounds. A file is a small project without clips.
#include "Project.h"

#include <QStringList>
#include <map>
#include <vector>

namespace halfstar::trackfiles {

QString folder();
QStringList list();                     // names, sorted
bool exists(const QString& name);
// A group is kept with the tracks inside
bool save(const Project& p, int track, const QString& name, QString* error);
bool trash(const QString& name);
bool load(const QString& name, Project& into, QString* error);

// What is left of a project when only a track is kept
void only(const Project& p, int track, Project& out);
// Adds the tracks of such a project at the end of another one. A track sent to a bus that the song
// already has goes there. Returns the id of the first one, 0 when there is nothing to add
struct Moved {                          // where things of the file went
    std::map<int, int> tracks;
    std::vector<std::pair<QString, QString>> settings;     // beginnings of parameter ids: "tr/3/", "tr/12/"
    QString param(const QString& id) const;     // empty: it is not one of these tracks
};
int add(Project& p, const Project& from, Moved* moved = nullptr);

} // namespace halfstar::trackfiles
