#pragma once
// From what was heard in a clip to the notes of the project
#include "Transcriber.h"
#include "core/Project.h"

namespace halfstar::transcriber {

struct Place {
    double ticksPerSecond = 192;    // of the clip, at the tempo its sound was made at
    int length = TICKS_PER_BAR;     // of the clip; what is heard after it is left out
    int grid = 0;                   // notes start on it; 0 = as they were played
    int scaleRoot = 0;
    ScaleType scale = ScaleType::None;  // notes outside of it move to the closest one
    int transpose = 0;
};
// Times count from the start of the clip. One note at a time: none overlaps the next
std::vector<Note> melodyNotes(const std::vector<HeardNote>& heard, const Place& place);
std::vector<Note> drumNotes(const std::vector<HeardHit>& heard, Drum drum, int key, const Place& place);

} // namespace halfstar::transcriber
