#pragma once
// A voice that sings along with itself: the same recording, its notes moved in the scale of the song and
// to the chords that are played. What is written are ordinary clips, whose notes the Voice tab shows
#include "Songwriter.h"
#include "audio/Voice.h"
#include "core/Project.h"

#include <map>
#include <set>
#include <vector>

namespace halfstar::choir {

struct Part {
    const char* name;           // also that of its track
    const char* hint;
    int degrees;                // notes of the scale; 7 is an octave
    bool twice;                 // one on the left, one on the right
};
const std::vector<Part>& parts();

// The key of the song, or the one that is sung when it has none
songwriter::Key keyOf(const Project& p, const std::vector<voice::Sung>& sung);
// What goes with a key that is sung. chord: the keys that are played then, in any octave; may be empty
int along(int key, int degrees, const songwriter::Key& scale, const std::vector<int>& chord);

using Heard = std::map<QString, std::vector<voice::Sung>>;     // the notes of each recording
struct Options {
    std::set<int> parts;        // which ones
    std::vector<int> clips;     // audio clips of one track
};
// The new tracks, in a group when there are several. The project is locked by the caller. Returns the group
// or the track, 0 when nothing is sung
int write(Project& p, const Heard& heard, const Options& options);

} // namespace halfstar::choir
