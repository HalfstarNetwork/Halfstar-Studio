#pragma once
// Inside of the sound banks: what SoundBank.cpp, SoundFontFile.cpp and SfzFile.cpp share.
// Files come from anywhere: nothing they say is trusted, sizes and places are always checked.
#include "SoundBank.h"

#include <QByteArray>

namespace halfstar::soundbank {

// Memory that the recordings of a preset may take
constexpr qint64 MAX_BYTES = 3ll << 30;

struct WaveJob { QString path; std::shared_ptr<Wave> wave; };
std::shared_ptr<Wave> decodeFile(const QString& path);              // WAV, AIFF, FLAC, OGG, MP3; nullptr: cannot be read
std::shared_ptr<Wave> decodeMemory(const char* data, qsizetype size);
void decodeAll(std::vector<WaveJob>& jobs);                         // on several processors

namespace sf2 {
QStringList presets(const QString& path, QString* error);
std::shared_ptr<Preset> load(const QString& path, int preset, QString* error);
}
namespace sfz {
QStringList presets(const QString& path, QString* error);
std::shared_ptr<Preset> load(const QString& path, int preset, QString* error);
QStringList files(const QString& path);
}

} // namespace halfstar::soundbank
