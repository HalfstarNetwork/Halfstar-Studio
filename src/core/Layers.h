#pragma once
// Layers: instrument tracks that play the notes of another one (Track::notesFrom) besides their own,
// each with its own mix, effects and note effects. Two instruments on one melody are two tracks and
// one set of clips. Every function expects the project to be locked.
#include "Project.h"

namespace halfstar::layers {

int source(const Project& p, int track);                // the track whose notes it plays, 0: only its own
std::vector<int> of(const Project& p, int track);       // the layers of a track, in list order
bool canFollow(const Project& p, int track, int from);
// Plays the notes of "from" (0: only its own). Its own layers go along: there is one level of them
bool follow(Project& p, int track, int from);
// Gives it a copy of the clips it plays, to be changed alone. They still share their notes, as
// duplicated clips do, when "linked"
int takeNotes(Project& p, int track, bool linked);
// A new track after a track and the layers it has. Returns its id
int add(Project& p, int track, InstrumentType type, const QString& name);
// Lets go of tracks that no longer exist, or that are layers themselves
void repair(Project& p);

} // namespace halfstar::layers
