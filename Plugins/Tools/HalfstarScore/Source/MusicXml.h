// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#pragma once
// MusicXML: scores go to and come from MuseScore, Sibelius, Finale, Dorico...
#include "Notation.h"
#include "core/Extensions.h"

namespace halfstar::score {

bool writeXml(const QString& path, const Score& score, const QString& title, const QString& composer, QString* error);
bool readXml(const QString& path, std::vector<NoteTrack>& tracks, double* bpm, QString* error, TimeSignature* meter = nullptr);     // meter: left as it is when the score has none
// The score of notes that are in no project
Score fromNotes(const std::vector<NoteTrack>& tracks, double bpm, const TimeSignature& meter = {});

} // namespace halfstar::score
