#pragma once
// Instruments of your own: SFZ files written by the application, to be played by a SoundFont track.
//
// - From another instrument: its notes are recorded one by one, with several strengths. Held notes
//   get a loop, and die away as they did. A heavy plugin becomes light, and can be given to somebody
//   who does not have it.
// - From recordings: the note of each one is heard, and they are spread on the keyboard.
#include "Project.h"

#include <functional>

namespace halfstar::own {

struct Detail {
    int lowKey = 24, highKey = 96;
    int step = 4;                       // semitones between two recorded keys
    std::vector<int> velocities { 127 };
    double held = 4;                    // seconds; notes that die away by themselves are kept longer
};
Detail light();                         // small and quick
Detail detailed();                      // more keys, three strengths

bool canBeSampled(const Track& t);
// Records the instrument of a track, without its effects. progress returns false to give up.
// Returns the SFZ file; empty: see error
QString sample(int track, const Detail& detail, const std::function<bool(double)>& progress, QString* error);
// The files are copied next to the instrument. When most of them have no pitch, one key each: a kit
QString fromRecordings(const QStringList& files, QString* error);

QString folder();                       // where they are written
QStringList list();                     // the SFZ files that are there

// A loop in a held note: where it starts, once the end was melted into it. 0: too short for one.
// The loop ends at the end of the sound
int makeLoop(std::vector<float>& l, std::vector<float>& r, int sampleRate);

} // namespace halfstar::own
