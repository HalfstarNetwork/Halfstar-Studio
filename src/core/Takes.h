#pragma once
// Recording over a loop: every pass is kept as a take, in one file. What is sung again at the same
// place is a take too, in its own file (Clip::sung). A clip shows one take at a time; cutting it and
// choosing another take for each part builds the best performance.
#include "Project.h"

#include <functional>
#include <vector>

namespace halfstar::takes {

struct Recording {
    QString path;
    int start = 0;              // tick where it began
    double length = 0;          // ticks
    int loopStart = 0, loopEnd = 0;
    int wraps = 0;              // times the loop started again meanwhile
};

// Adds the clip of a recording to an audio track. What the track had there makes room, and goes on as
// other takes. Returns its id
int place(Project& p, int track, const Recording& r);
// Only the loop section was to be recorded: what the track had there makes room, and the rest of the
// file, sung before and after, stays under the edges of the clip. 0 when the section was not reached
int punch(Project& p, int track, const Recording& r);
// Shows another take (0 = the first one)
void choose(Clip& c, int take);

// The best of every take: what is heard of a recording made over a loop, part by part, and the clips
// that play it. They come from the same passes, at the same place of the song
struct Part { int from = 0, to = 0, take = 0, clip = 0; };
struct Passage {
    int track = 0, count = 0;           // how many takes
    int from = 0, to = 0;
    std::vector<Part> parts;            // in order; there may be holes between them
    const Part* at(int tick) const;
};
Passage passage(Project& p, int clip);        // no parts: not a clip with takes
// This take is heard from one tick to the other. The joints melt into one another; neighbours that play
// the same take become one clip. soundLength: of the whole file that a clip plays, in ticks. Returns the
// clip that plays the take
int use(Project& p, int clip, int from, int to, int take, const std::function<int(const Clip&)>& soundLength);
// One take, whole, on an audio track of its own right after this one: a voice that is doubled. Returns the track
int apart(Project& p, int clip, int take);

} // namespace halfstar::takes
