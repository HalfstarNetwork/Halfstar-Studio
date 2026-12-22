#pragma once
// The .flp format, from what can be seen in files and from public notes about them. A header, then a
// long list of events: a number, and a value whose size depends on the number
//   0..63 one byte · 64..127 two · 128..191 four · 192..255 a length, then as many bytes
// Some of them say what the following ones are about: a channel, a pattern, a place of the mixer.
#include "core/Exchange.h"

#include <QByteArray>
#include <cstdint>
#include <vector>

namespace halfstar::flp {

enum Id : uint8_t {
    ChannelOn = 0, Numerator = 17, Denominator = 18, ChannelType = 21, MixerSlot = 22,
    NewChannel = 64, NewPattern = 65, OldTempo = 66, Step = 91, OldTempoFine = 93, NewArrangement = 99,
    ChannelColor = 128, RootKey = 135, MarkerPlace = 148, PatternColor = 150, Tempo = 156,
    ChannelName = 192, PatternName = 193, Title = 194, SampleFile = 196, Version = 199, PluginKind = 201, PluginName = 203,
    InsertName = 204, MarkerName = 205, Levels = 219, Notes = 224, MixerValues = 225, Playlist = 233, InsertStart = 236, PlaylistTrack = 238
};
enum Kind { Sampler = 0, Generator = 2, Layer = 3, AudioClip = 4, Automation = 5 };

constexpr int PATTERN_BASE = 20480;     // playlist: below, a channel; above, a pattern
constexpr int LAST_TRACK = 198;         // playlist tracks are counted from the last one, in FL Studio 11
constexpr int FULL = 12800;             // level of the mixer at 0 dB, twice the middle of a pan
constexpr int USUAL = 10000;            // level of a new channel

struct Event {
    uint8_t id = 0;
    uint32_t value = 0;
    QByteArray data;            // 192 and above
};
struct File {
    int ppq = 96, channels = 0;
    std::vector<Event> events;
};

// Numbers in little endian, 0 past the end
uint32_t number(const QByteArray& d, qsizetype at, int bytes);
void append(QByteArray& d, uint32_t value, int bytes);

bool load(const QString& path, File& file, QString* error);
QByteArray toBytes(const File& file);

bool read(const QString& path, Project& p, QStringList* notes, QString* error);
bool write(const QString& path, const exchange::Song& song, QStringList* notes, QString* error);

} // namespace halfstar::flp
