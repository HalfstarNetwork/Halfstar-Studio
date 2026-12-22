#pragma once
// Projects of other studios. A plugin reads and writes one format (Extensions::projectFormats); what
// they all need is here: the song in simple terms, sounds that stay on another computer, the
// instruments that play instead of those of the other studio, and telling what was left behind.
#include "Extensions.h"

#include <QHash>

namespace halfstar::exchange {

// ---- Reading ---------------------------------------------------------------------------------
// The file of a sound: where the project says it is, next to the project, or in the folders inside.
// "" when it is nowhere
QString findSound(const QString& path, const QString& projectFolder);
// A sound of Halfstar that resembles one by its name ("Kick Basic", "FPC Snare 4"); "" when none does
QString similarSound(const QString& name);
// The instrument of Halfstar that is the closest to a name ("Strings Section", "HIP_Bass")
void playInstead(Track& t, const QString& name);
// A clip that plays a pattern. Its notes are shared with the other clips of the pattern
Clip& addClip(Project& p, int track, int pattern, int start, int length, int offset = 0);
int addPattern(Project& p, std::vector<Note> notes, int length);

// ---- Writing ---------------------------------------------------------------------------------
struct Part {
    int start = 0, length = 0;      // ticks
    QString name;
    std::vector<Note> notes;        // from the start of the part, as they are heard. Audio tracks: none
};
struct Line {
    QString name;
    QColor color;
    bool instrument = false;
    bool muted = false;
    QString sound;                  // the sound of a simple sampler, copied next to the file
    QString recording;              // what the track sounds like, from the beginning of the song
    double seconds = 0;             // length of the recording
    std::vector<Part> parts;
};
struct Song {
    QString title;
    double bpm = 120;
    std::vector<TempoPoint> tempos;
    TimeSignature meter;
    std::vector<Marker> markers;
    int length = 0;                 // ticks
    int rate = 48000;
    float level = 1;                // gain of the master
    std::vector<Line> lines;
};
// Records every track of the current project into a folder and describes the song
bool describe(Song& song, const QString& folder, const std::function<bool(double)>& progress, QString* error);

// ---- For the user ----------------------------------------------------------------------------
const ProjectFormat* formatOf(const QString& path);
bool open(const ProjectFormat& format, const QString& path, QStringList* notes, QString* error);
bool save(const ProjectFormat& format, const QString& path, const std::function<bool(double)>& progress, QStringList* notes, QString* error);
// The same with windows: choose the file, wait, read what could not be taken over
void openWith(const QString& formatId, QString path = {});
void saveWith(const QString& formatId);

} // namespace halfstar::exchange
