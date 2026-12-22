#pragma once
// Recordings cut and put together again: the silences of a take, the joints between clips.
#include "ClipEditing.h"

namespace halfstar {
struct Sample;
}

namespace halfstar::cuts {

// A part of the sound of a clip, in ticks from the beginning of this sound (as Clip::offset)
using Part = std::pair<int, int>;

// Where something is heard in the part that a clip plays: words, phrases, hits. What is quiet compared
// with the rest is silence, whatever the noise of the room. Empty: silent all along
std::vector<Part> phrases(const Clip& c, const Sample& sound, double projectBpm);
// One clip per part instead of the whole: they stay where they are in the song. Returns the clips
clips::Ids keep(Project& p, int clip, const std::vector<Part>& parts);

// Clips of a track that overlap, or follow each other, melt into one another. Clips that only touch
// give a little of what was cut away, when there is some: how long their sound is, by id, in ticks.
// Returns how many joints
int crossfade(Project& p, const clips::Ids& ids, const std::map<int, int>& soundLengths);

// The end of one clip and the beginning of the next are the same sound, uncut
bool seamless(const Clip& a, const Clip& b);

// Note clips of a track become one, with the notes that were heard. Returns it, 0 when there are fewer than two
int joinNotes(Project& p, const clips::Ids& ids, int track);
// Audio clips of a track become one recording, before the effects of the track. The clips that are muted stay
int joinAudio(const clips::Ids& ids, int track, QString* error);

} // namespace halfstar::cuts
