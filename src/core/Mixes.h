#pragma once
// Several mixes of one song: the volume, the pan, the mute, the sends and the effects of every track
// and of the master, under a name. One of them is being worked on; going to another one keeps the
// one that is left as it is, as A and B do for an effect. Every function expects the project to be locked.
#include "Project.h"

namespace halfstar::mixes {

const Mix* find(const Project& p, int id);
// Keeps the mix as it is now and goes on in a copy of it. Returns the id of the copy
int add(Project& p);
// An effect that a mix does not know is turned off, not removed: what moves its settings stays
bool go(Project& p, int id);
void rename(Project& p, int id, const QString& name);
// The one next to it takes its place. With a single one left, there is nothing to compare: the list is empty
bool remove(Project& p, int id);
// The settings that the plugins of a mix had, by effect uid: the engine gives them back
std::map<int, QByteArray> pluginStates(const Mix& m);

} // namespace halfstar::mixes
