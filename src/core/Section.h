#pragma once
// The section being worked on: the loop section, shown by the Sequencer and the Piano roll.
// SectionClip places the notes of a clip (which may repeat a short pattern, or show a part of
// a long one) on the ticks of the section, 0 being its first bar.
#include "Project.h"

#include <vector>

namespace halfstar::section {

struct SectionClip {
    int clip = 0;              // clip id
    int patternId = -1;
    int from = 0, to = 0;      // part of the section the clip covers
    int local = 0;             // pattern tick heard at `from`
    int period = TICKS_PER_BAR; // pattern length: it repeats after this many ticks

    static int mod(int a, int b) { return ((a % b) + b) % b; }
    int editEnd() const { return std::min(to, from + period); }            // after this, repeats
    int viewOf(int start) const { return from + mod(start - local, period); } // may be >= to: not in the section
    int patternTickOf(int view) const { return mod(view - from + local, period); }
    bool shows(const Note& n) const { return n.start < period && viewOf(n.start) < to; }
};

inline int length(const Project& p) { return std::max(p.meter.barTicks(), p.loopEnd - p.loopStart); }

// Every note clip of a track inside the section, in time order
std::vector<SectionClip> clips(const Project& p, int track);
// The one to edit: `preferred` when it is there, otherwise the first
bool active(const Project& p, int track, int preferred, SectionClip* out);

// Finds the note clip at a tick of the project, or fills the empty part of the section with
// a new one (never over another clip). Returns 0 for tracks without notes.
int clipAt(Project& p, int track, int tick, bool create, bool* created = nullptr);

// Writes the repeats of a pattern out as notes, so that every bar can be changed: the
// pattern becomes at least `ticks` long and sounds the same
void unroll(Pattern& pattern, int ticks);

// Moves the section over a clip, to edit it. When the clip repeats a pattern: over the repeat
// heard at `tick` of the project (-1 = the first one).
void focus(Project& p, const Clip& clip, int tick = -1);

// Rows of different lengths: bars after which they all start together again, 0 when it takes
// more than 32
int barsToMeet(const Project& p);
// A section of this many bars from the same start. The clips that filled it go on repeating to the
// new end, unless another clip is in the way
void extend(Project& p, int bars);

// 3/4, 6/8... The section keeps its bars, and what is empty follows; notes stay where they are
void setMeter(Project& p, TimeSignature meter);

// "Bar 1" or "Bars 1 – 4"
QString text(const Project& p);

} // namespace halfstar::section
