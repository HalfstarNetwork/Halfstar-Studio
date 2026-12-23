#pragma once
// The voice of a producer, said over a copy of the song that is sent to be heard and not yet used.
// The music steps back while it speaks; everything else is as it was, to the sample.
#include "Sample.h"

#include <vector>

namespace halfstar::voicetag {

// at: where it begins, in samples. The ones that the song is too short for are left out.
// Returns how many times it is heard
int say(std::vector<float>& L, std::vector<float>& R, int rate, const Sample& tag, const std::vector<long long>& at);

} // namespace halfstar::voicetag
