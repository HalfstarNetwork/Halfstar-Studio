#pragma once
// What players show about a song: written in the files that are exported, after their sound.
//   MP3   an ID3v2.3 tag
//   FLAC  a Vorbis comment
//   WAV   a LIST INFO chunk (title, artist)
#include <QString>

namespace halfstar {

class Project;

struct SongTags {
    QString title, artist;
    double bpm = 0;             // 0: not said
    QString key;                // "Am", "F#", empty without a scale
    QString lyrics;             // without the names of the parts
};

SongTags tagsOf(const Project& p, const QString& artist);       // the project is locked by the caller

namespace tags {
// The file keeps its sound, to the bit. False when it cannot be written, or is not one of these formats:
// it is then left as it was
bool write(const QString& path, const SongTags& tags);
} // namespace tags

} // namespace halfstar
