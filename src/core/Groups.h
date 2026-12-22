#pragma once
// Groups of tracks. A group is a bus (Track::group) that its tracks go through; they follow it in
// the list, and are hidden when it is folded. Every function expects the project to be locked.
#include "Project.h"

namespace halfstar::groups {

int groupOf(const Project& p, int track);       // the group a track is directly in, 0 when none
std::vector<int> parents(const Project& p, int track);  // from the outermost to the closest
std::vector<int> members(const Project& p, int group);  // with those of the groups inside, in list order
bool hidden(const Project& p, int track);       // in a group that is folded

// Puts tracks in a new group, where the first of them was. Returns its id, 0 when there is nothing to group
int create(Project& p, const std::vector<int>& tracks, const QString& name = QStringLiteral("Group"));
void join(Project& p, int track, int group);    // at the end of it
void leave(Project& p, int track);              // right after the group it was in
void dissolve(Project& p, int group);           // its tracks go where it went
// Moves a track before another one (0: at the end). A group takes its tracks along, and a track
// that lands between those of a group joins it, or leaves the one it was in
void move(Project& p, int track, int before);

} // namespace halfstar::groups
