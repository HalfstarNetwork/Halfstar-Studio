#pragma once
// Standard MIDI File (.mid) import and export of notes.
#include "core/Project.h"
#include <QString>
#include <vector>

namespace halfstar::midi {

struct Track {
    QString name;
    std::vector<Note> notes; // ticks converted to Halfstar PPQ
    bool drums = false;      // channel 10: each key is a drum, in the order of General MIDI
    int program = -1;        // the instrument it asks for, 0..127, -1 when it does not say
};

// How the song counts and how fast it goes. bpm 0 and an invalid meter: the file does not say
struct Time {
    double bpm = 0;                     // at the beginning
    std::vector<TempoPoint> tempos;     // later
    TimeSignature meter { 0, 0 };       // the first one: a project has only one
};

// Reads every track that contains notes
bool read(const QString& path, std::vector<Track>& tracks, Time* time, QString* error);
// Adds a file to a song, each track with an instrument that resembles the one it asks for. An empty song takes
// its tempos and its time signature. The project is locked by the caller
void toProject(Project& p, const std::vector<Track>& tracks, const Time& time, const QString& name);
// Writes one or more tracks (format 1)
bool write(const QString& path, const std::vector<Track>& tracks, const Time& time, QString* error);

} // namespace halfstar::midi
