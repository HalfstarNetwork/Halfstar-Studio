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

struct Signature { int beats = 4, unit = 4; };

// Reads every track that contains notes. bpm is set from the first tempo event, signature from the first one.
bool read(const QString& path, std::vector<Track>& tracks, double* bpm, QString* error, Signature* signature = nullptr);
// Writes one or more tracks (format 1) at the given tempo
bool write(const QString& path, const std::vector<Track>& tracks, double bpm, QString* error, Signature signature = {});

} // namespace halfstar::midi
