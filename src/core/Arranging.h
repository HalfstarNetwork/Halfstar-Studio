#pragma once
// Composition helpers shared by the editors: song sections, grooves, and what the other
// tracks play next to a clip. Functions that take a Project expect its lock to be held.
#include "Extensions.h"
#include "NoteEdits.h"
#include "Project.h"

namespace halfstar::arranging {

// The notes of a track as the song plays them, from its first bar: clips and their repeats, transposed.
// What is muted is left out
std::vector<Note> songNotes(const Project& p, int track);

// The chords of the song: those of the track that plays the most of them, or else what the tracks play together
std::vector<noteedits::ChordSpan> songChords(const Project& p);

// --- Song sections (markers of the arrangement ruler) ---
QStringList sectionNames();                             // Intro, Verse, Chorus, Drop...
QColor sectionColor(const QString& name);               // the same name always has the same colour
// Section covering a tick: [start, end). The last one runs to the end of the song.
struct SectionRange { int index = -1, start = 0, end = 0; };
SectionRange sectionAt(const Project& p, int tick);

// --- Time ranges (whole song, all tracks) ---
void splitAt(Project& p, int tick);                     // cuts every clip crossing a tick
void insertTime(Project& p, int tick, int length);      // empty space; what follows moves right
void removeTime(Project& p, int start, int end);        // what follows moves left
// Linked copy of [start, end) right after it; what follows moves right
void duplicateTime(Project& p, int start, int end);

// --- Notes next to a clip ---
// Notes the other tracks play during a clip, in the clip's pattern ticks. Drum rows
// (samplers playing a single key) are left out when melodicOnly is set.
std::vector<Note> notesAround(const Project& p, const Clip& clip, bool melodicOnly);

// --- Grooves ---
QString drumRole(const Track& t);                       // "kick", "hat"..., empty when it is not a drum
QString groovePath(const GrooveRow& row);                // its sound, empty when the pack is off
void writeSteps(Pattern& pat, const QString& steps, float swing, int barTicks = TICKS_PER_BAR);
struct GrooveOptions { bool setTempo = false; bool useSounds = false; };
void applyGroove(const Groove& g, const GrooveOptions& options); // takes the lock itself, commits

} // namespace halfstar::arranging
