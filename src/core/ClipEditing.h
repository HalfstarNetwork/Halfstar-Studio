#pragma once
// Edits of one or several clips of the arrangement, whatever is on the screen
#include "Project.h"

#include <set>

namespace halfstar::clips {

using Ids = std::set<int>;

// Cuts a clip in two; returns the id of the right part (0 when the tick is outside)
int split(Project& p, int id, int tick);
// Copies the clips `by` ticks later; note clips stay linked, or get their own notes. Returns the copies.
Ids duplicate(Project& p, const Ids& ids, int by, bool linked);
void remove(Project& p, const Ids& ids);
// Removes them, and brings what follows on their tracks to where they began
void removeAndClose(Project& p, const Ids& ids);
// Moves clips in time and across tracks of the same kind (rows: tracks down), all or nothing, and puts them on top
void move(Project& p, const std::vector<Clip>& from, int ticks, int rows);
// Makes a clip play faster or slower so that it lasts length ticks: a sound keeps its pitch, notes and
// automation come closer or go apart. from: the clip as it was, with its notes. One that is linked to
// others must have been made unique. right: its end stays where it is. Returns how much longer it is
double stretch(Project& p, const Clip& from, const Pattern* notes, int length, bool right);
// What is in a clip moves by some ticks, its edges do not. most: the length of a sound, in ticks
void slip(Project& p, const Clip& from, int ticks, int most);
// Start of the first one and end of the last one
std::pair<int, int> range(const Project& p, const Ids& ids);

// Clipboard: keeps the notes of the clips, so it also works after they were deleted
struct Clipboard {
    std::vector<Clip> clips;
    std::vector<Pattern> patterns;
    int start = 0;
};
Clipboard copy(const Project& p, const Ids& ids);
// Pastes at a tick, on the original tracks (clips of a track that is gone are left out)
Ids paste(Project& p, const Clipboard& board, int at);

} // namespace halfstar::clips
