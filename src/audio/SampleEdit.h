#pragma once
// Edits of a sound. They always make a new sound: the file of the user is never changed.
#include "Sample.h"

namespace halfstar::edit {

using NewSample = std::shared_ptr<Sample>;

NewSample crop(const Sample& s, double from, double to);   // fractions, 0..1
NewSample reverse(const Sample& s);
NewSample normalize(const Sample& s);                      // the loudest point just under 0 dB
// Where the sound really starts and ends (fractions); 0, 1 when it is silent all along
std::pair<double, double> heardPart(const Sample& s, float belowDb = -50);
float peak(const Sample& s, double from = 0, double to = 1);

// Writes an edited sound next to the others of the project: "Kick.wav" gives "Kick edit.wav", then
// "Kick edit 2.wav". Returns the path, empty when it could not be written
QString save(const Sample& edited, const QString& original, const QString& folder, QString* error = nullptr);

} // namespace halfstar::edit
