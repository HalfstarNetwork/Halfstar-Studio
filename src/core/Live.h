#pragma once
// Playing the clips of a song by hand, out of order: its scenes, and what was played written back
// into the Arrangement. The clips themselves are those of the Arrangement
#include "Project.h"

#include <vector>

namespace halfstar::live {

// A place of the song where something begins: a part that was named, otherwise any new clip
struct Scene { QString name; int start = 0, end = 0; };
std::vector<Scene> scenes(const Project& p);
// The clip a track plays in a scene, 0 when it is silent there
int clipIn(const Project& p, int track, const Scene& scene);

// A clip that was heard from one tick to another
struct Heard { int track = 0, clip = 0; double from = 0, to = 0; };
// Writes it after the end of the song. Returns the tick where it begins, -1 when there is nothing
int write(Project& p, const std::vector<Heard>& heard);

} // namespace halfstar::live
