#pragma once
// The form of a finished song, by ear: where its parts begin, how long they last, and what plays in each
#include "SongForm.h"

namespace halfstar {
struct Sample;
}

namespace halfstar::songform {

// Without sections when no regular beat is heard. bpm: the tempo to expect, the one of the project
Form listen(const Sample& s, double bpm, int beatsInBar = 4);

} // namespace halfstar::songform
