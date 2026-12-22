#pragma once
// Turns what a track or a clip sounds like into a recording, on an audio track of its own: to cut
// it, reverse it, stretch it, or send it to someone. What it was made from is kept, muted.
#include "Project.h"

#include <functional>

namespace halfstar::bounce {

// progress returns false to give up. They return the new clip, 0 on failure: see error
int track(int id, const std::function<bool(double)>& progress, QString* error);
int clip(int id, const std::function<bool(double)>& progress, QString* error);

// The notes that the plugin of a track plays itself (its arpeggiator, its patterns), written in a clip
// of a new track, for any instrument. The whole song, or the loop section of a track without clips;
// clipId: that clip only. The original is kept, muted
int notes(int trackId, int clipId, const std::function<bool(double)>& progress, QString* error);

} // namespace halfstar::bounce
