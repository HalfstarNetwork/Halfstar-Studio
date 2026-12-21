#pragma once
// Sampling: what is done to the project with a sound that was analysed or cut in slices
#include "Project.h"

namespace halfstar::sampling {

// Slicing mode of the sampler whose slices are placed by the user
constexpr int BY_HAND = 5;

// The sampler gets another sound. What was a place in the previous one (start, end, loop, slices)
// means nothing in the new one
void setSound(Track& t, const QString& path);

// Notes that play the slices one after the other as they are in the sound, at the tempo of the
// project: slice i is on key root + i. bpm: tempo of the sound; 0 = one slice per step
std::vector<Note> sliceNotes(const std::vector<float>& slices, double seconds, double bpm, int root);

// Length of a whole audio clip's sound on the timeline
int sourceTicks(const Clip& c, double seconds, double projectBpm);
// Corrects the tempo of the loop played by a clip; the clip keeps playing the same part of it
void setClipTempo(Clip& c, double bpm);
// The clip now plays `path`, its sound backwards: the same part of it is heard
void reverseClip(Clip& c, const QString& path, double seconds, double projectBpm);

// New sampler track that plays an audio clip in slices, with its notes at the same place. The clip
// is muted. Returns the id of the track, 0 when there is nothing to slice
int clipToSampler(Project& p, int clipId, const std::vector<float>& slices, double seconds);

// The sound plays `note` (MIDI key and cents): tunes the sampler so that every key is right. The
// root moves by six semitones at most, and the notes of the track follow it: they sound the same
void tuneTo(Project& p, int trackId, double note);

} // namespace halfstar::sampling
