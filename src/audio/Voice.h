#pragma once
// One voice, or an instrument that plays one note at a time: its pitch from moment to moment, the
// notes that are sung, and the same recording with some of them moved. Never on the audio thread
#include "Sample.h"
#include "core/Project.h"

#include <vector>

namespace halfstar::voice {

// What is heard every STEP seconds
constexpr double STEP = 0.01;
struct Contour {
    std::vector<float> pitch;       // MIDI key with cents, -1 when there is none (breaths, consonants)
    std::vector<float> level;
    float at(double seconds) const; // between two looks; -1 when there is none
};
Contour contour(const std::vector<float>& mono, float sampleRate);
// That of a file. Heard once, then kept
std::shared_ptr<const Contour> contourOf(const QString& path);

struct Sung {
    double from = 0, to = 0;        // seconds
    float pitch = 60;
    float velocity = 0.8f;
};
// tuning: how far from the keys the singer is all along, in semitones
std::vector<Sung> notes(const Contour& c, float* tuning = nullptr);

// How far a moment is moved, in semitones
float shiftAt(const Contour& c, const std::vector<VoiceNote>& notes, double seconds);
// The recording with its notes where they are wanted. The timbre stays that of the singer
SamplePtr retuned(const Sample& s, const Contour& c, const std::vector<VoiceNote>& notes);

} // namespace halfstar::voice
