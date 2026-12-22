#pragma once
// A song that is ready to be heard by others: it is listened to from start to end, then its master
// gets a gentle EQ and a limiter, set for where the song goes. What was done is said in plain words.
#include "Project.h"
#include "audio/Sample.h"

#include <array>
#include <functional>
#include <vector>

namespace halfstar::finish {

struct Goal {
    float lufs = -14;           // how loud
    float tone = 0.5f;          // how far to go towards the tone of finished songs, 0: not touched
    SamplePtr reference;        // a song whose tone is wanted, none: what finished songs have in common
};

struct Report {
    float before = -100, after = -100, peak = -100;     // LUFS, LUFS, true peak in dB
    bool held = false;          // it would have been crushed: it stays under the loudness that was asked
    QStringList tone;           // "Around 400 Hz: −2.1 dB, less muddy"
};

// What an average moment of a song holds, by third of octave from 25 Hz to 16 kHz, in decibels.
// Quiet parts are left out
inline constexpr int BANDS = 29;
double bandHz(int band);
using Tone = std::array<double, BANDS>;
Tone toneOf(const std::vector<float>& L, const std::vector<float>& R, double sampleRate);
const Tone& usualTone();

// The bands of the EQ that bring one tone nearer to the other, in decibels, whatever the loudness of both
struct Band { double hz; const char* shape; const char* more; const char* less; float gain = 0; };
std::vector<Band> bandsFor(const Tone& now, const Tone& wanted, float strength, float most);

// False when it was stopped, or when nothing is heard. The effects that a first time added are set
// again, not added twice
bool run(const Goal& goal, const std::function<bool(double)>& progress, Report& out, QString* error);

} // namespace halfstar::finish
