#pragma once
// A song at a glance: its tracks from top to bottom, its clips and their notes from left to right.
// Shown on the projects and the templates of the welcome screen.
#include "Project.h"

namespace halfstar {

struct SongPicture {
    struct Mark {
        int row = 0;
        int from = 0, to = 0;       // ticks
        float pitch = -1.f;         // a note: 0 the lowest of its track, 1 the highest; negative: a whole clip
        bool sound = false;         // a clip of audio
        QColor color;
    };
    int length = 0;                 // ticks; 0: an empty song
    int rows = 0;                   // tracks that play something
    std::vector<Mark> marks;

    static SongPicture of(const Project& p);
};

} // namespace halfstar
