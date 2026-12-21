#pragma once
// Hears notes and drum hits in a sound. Works on samples only: nothing here knows about projects.
#include <vector>

namespace halfstar::transcriber {

struct HeardNote {
    double start = 0, end = 0;  // seconds
    int key = 60;
    float velocity = 0.8f;
};
// One note at a time: a voice, a bass, a whistle, a solo. Somebody who sings a little low all
// along is understood: notes are counted from their own tuning
std::vector<HeardNote> melody(const std::vector<float>& mono, float sampleRate);

enum class Drum { Kick, Snare, Hat };
struct HeardHit {
    double at = 0;              // seconds
    Drum drum = Drum::Kick;
    float velocity = 0.8f;
};
std::vector<HeardHit> drums(const std::vector<float>& mono, float sampleRate);

} // namespace halfstar::transcriber
