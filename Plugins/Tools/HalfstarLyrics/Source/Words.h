// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#pragma once
// The words of a song (Project::lyrics): written as one text, timed line by line, and exchanged with
// other programs. Functions that take a Project expect its lock to be held.
#include "Speech.h"
#include "core/Extensions.h"
#include "core/Project.h"

#include <vector>

namespace halfstar::lyrics {

// The language chosen in the Lyrics tab, or the one the words are in
Language languageOf(const Project& p);

// "[Chorus]" is not sung: it names what follows
bool isHeading(const QString& line);
QString headingName(const QString& line);               // "Chorus"
inline bool isSung(const LyricLine& l) { return !l.text.trimmed().isEmpty() && !isHeading(l.text); }

QString text(const Project& p);
// The text was edited: lines that are still there, or that were only corrected, keep their place in the song
void setText(Project& p, const QString& text);

// The line being sung at a tick, -1 before the first one
int lineAt(const std::vector<LyricLine>& lines, double tick);
// The line that is sung after it, -1 when it is the last one. line: -1 for the first
int lineAfter(const std::vector<LyricLine>& lines, int line);
// A line begins here. Those written after it cannot begin before: they wait for another place
void setTime(std::vector<LyricLine>& lines, int line, int tick);

// Shares the bars of each section of the Arrangement between the lines under the heading of the same name
// ("[Chorus]", the second one on the second Chorus). Parts that are already timed are left alone.
// Returns how many lines were placed
int placeOnSections(Project& p);
// The section of the Arrangement (index of its marker) that a heading is about, -1: none
int sectionOf(const Project& p, int heading);
QString textFromSections(const Project& p);             // the headings, to begin with

struct LineInfo {
    bool heading = false;
    int syllables = 0;
    int rhyme = -1;         // the same number for the lines of a verse that rhyme together, -1: with none
};
// A line cut to be sung, with its signs: "City lights," is "Ci-", "ty", "lights,"
std::vector<Syllable> cut(const QString& line, Language l);

std::vector<LineInfo> analyse(const std::vector<LyricLine>& lines, Language l);

// Files: LRC (players, karaoke) and SRT (subtitles of a video). Only what is timed can be written
QString toLrc(const Project& p);
QString toSrt(const Project& p);
// Takes the place of the lyrics of the project. False when no line has a time
bool fromLrc(Project& p, const QString& file);

} // namespace halfstar::lyrics
