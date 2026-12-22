#pragma once
// Recording over a loop: every pass is kept as a take, in one file. A clip shows one take at a
// time; cutting it and choosing another take for each part builds the best performance.
#include "Project.h"

namespace halfstar::takes {

struct Recording {
    QString path;
    int start = 0;              // tick where it began
    double length = 0;          // ticks
    int loopStart = 0, loopEnd = 0;
    int wraps = 0;              // times the loop started again meanwhile
};

// Adds the clip of a recording to an audio track. Returns its id.
int place(Project& p, int track, const Recording& r);
// Only the loop section was to be recorded: what the track had there makes room, and the rest of the
// file, sung before and after, stays under the edges of the clip. 0 when the section was not reached
int punch(Project& p, int track, const Recording& r);
// Shows another take (0 = the first one)
void choose(Clip& c, int take);

} // namespace halfstar::takes
