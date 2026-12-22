#pragma once
// The .als format, from what can be seen in files: XML, compressed as gzip does. Times are in quarter
// notes from the beginning of the song. A set has two ways to play its clips: a grid (Session) and a
// song from left to right (Arrangement)
#include "core/Exchange.h"

namespace halfstar::als {

bool read(const QString& path, Project& p, QStringList* notes, QString* error);
bool write(const QString& path, const exchange::Song& song, QStringList* notes, QString* error);

// A time signature is one number there: 4/4 is 201
inline int signatureNumber(const TimeSignature& m) { int power = 0; while (1 << power < m.unit) ++power; return m.beats - 1 + 99 * power; }
inline TimeSignature signatureOf(int number) { return { number % 99 + 1, 1 << std::min(6, std::max(0, number) / 99) }; }

} // namespace halfstar::als
