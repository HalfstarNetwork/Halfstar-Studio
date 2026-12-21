#pragma once
// A frozen track plays a recording of itself: its instrument and its effects are unloaded and use
// neither processor nor memory. The recording is made before the fader, so the mix stays free.
// Any change to what the track plays (notes, settings, effects, tempo) thaws it.
#include "Project.h"

#include <functional>

namespace halfstar::freeze {

// What the sound of a track depends on, up to its fader. The same text: the same sound.
QString fingerprint(const Project& p, int track);
// Thaws the tracks that changed since they were frozen, or whose recording is gone. Returns their names.
QStringList thawChanged(Project& p);
// A recording that is lost is no sound to look for: the track plays its instrument again
void thawLost(Project& p);

// Records and freezes a track. progress returns false to give up. False: see error
bool track(int id, const std::function<bool(double)>& progress, QString* error);
void thaw(int id);

} // namespace halfstar::freeze
