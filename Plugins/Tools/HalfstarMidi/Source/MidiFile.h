#pragma once
// Standard MIDI File (.mid) import and export of notes.
#include "core/Project.h"
#include <QString>
#include <vector>

namespace halfstar::midi {

struct Track {
    QString name;
    std::vector<Note> notes; // ticks converted to Halfstar PPQ
};

// How the song counts and how fast it goes. bpm 0 and an invalid meter: the file does not say
struct Time {
    double bpm = 0;                     // at the beginning
    std::vector<TempoPoint> tempos;     // later
    TimeSignature meter { 0, 0 };       // the first one: a project has only one
};

// Reads every track that contains notes
bool read(const QString& path, std::vector<Track>& tracks, Time* time, QString* error);
// Writes one or more tracks (format 1)
bool write(const QString& path, const std::vector<Track>& tracks, const Time& time, QString* error);

} // namespace halfstar::midi
