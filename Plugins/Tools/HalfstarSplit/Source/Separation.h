#pragma once
// Takes a stereo sound apart. No model that was trained: what separates the parts is what can be
// measured. Drums are short and hold every frequency at once, notes last and hold a few of them
// (Fitzgerald 2010; Driedger, Müller and Disch 2014); what is in the middle is the same on both sides.
//
// The last part is always what is left of the sound: added up, the parts are the original.
#include <QString>
#include <functional>
#include <vector>

namespace halfstar::separation {

struct Stereo {
    std::vector<float> left, right;
};
struct Piece {
    QString name;       // "drums"
    Stereo sound;
};

enum class Way { DrumsNotes, DrumsBassRest, VoiceMusic, MiddleSides, Count };

// Told how far it is, from 0 to 1; answers false to stop
using Progress = std::function<bool(double)>;

// Empty when it was stopped
std::vector<Piece> split(const Stereo& sound, float sampleRate, Way way, const Progress& progress);

// Both sides are the same: nothing can be told from its stereo image
bool isMono(const Stereo& sound);

} // namespace halfstar::separation
