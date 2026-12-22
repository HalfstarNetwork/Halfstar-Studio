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

// Reads every track that contains notes. bpm is set from the first tempo event, meter from the first time signature.
bool read(const QString& path, std::vector<Track>& tracks, double* bpm, QString* error, TimeSignature* meter = nullptr);
// Writes one or more tracks (format 1) at the given tempo
bool write(const QString& path, const std::vector<Track>& tracks, double bpm, QString* error, TimeSignature meter = {});

} // namespace halfstar::midi
