#include "Flp.h"

#include <QDir>
#include <QSaveFile>
#include <algorithm>
#include <cmath>
#include <map>

namespace halfstar::flp {

// Written as FL Studio 11 does: later versions open it, and its texts are plain
bool write(const QString& path, const exchange::Song& song, QStringList* notes, QString* error) {
    File file;
    file.ppq = PPQ;
    auto& out = file.events;
    const auto value = [&](uint8_t id, uint32_t v) { out.push_back({ id, v, {} }); };
    const auto data = [&](uint8_t id, const QByteArray& d) { out.push_back({ id, 0, d }); };
    bool strange = false;       // letters that this version cannot write
    const auto text = [&](uint8_t id, const QString& s) {
        QByteArray d;
        for (const QChar c : s) { if (c.unicode() > 0xff) strange = true; d.append(c.unicode() > 0xff ? '_' : char(c.unicode())); }
        d.append('\0');
        data(id, d);
    };

    // The clips: equal ones share a pattern
    struct PatternOut { int channel; QString name; std::vector<Note> notes; int length; };
    struct Item { int start, what, length, track; };
    std::vector<PatternOut> patterns;
    std::vector<Item> items;
    struct ChannelOut { QString name, sound; QColor color; int type; bool on; };
    std::vector<ChannelOut> channels;
    const auto same = [](const std::vector<Note>& a, const std::vector<Note>& b) {
        return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](const Note& x, const Note& y) { return x.start == y.start && x.length == y.length && x.key == y.key && x.velocity == y.velocity && x.slide == y.slide; });
    };
    int line = 0;
    for (const auto& l : song.lines) {
        if (l.instrument) {
            const int channel = int(channels.size());
            channels.push_back({ l.name, l.sound, l.color, Sampler, false });       // the recording is heard, or both would be
            const size_t first = patterns.size();
            for (const auto& part : l.parts) {
                if (part.notes.empty()) continue;
                size_t k = first;
                while (k < patterns.size() && !(patterns[k].length == part.length && same(patterns[k].notes, part.notes))) ++k;
                if (k == patterns.size()) patterns.push_back({ channel, part.name.isEmpty() ? l.name : l.name + QStringLiteral(" - ") + part.name, part.notes, part.length });
                items.push_back({ part.start, PATTERN_BASE + int(k) + 1, part.length, line });
            }
            ++line;
        }
        if (l.recording.isEmpty()) continue;
        items.push_back({ 0, int(channels.size()), int(std::ceil(TempoMap(song.bpm, song.tempos).tickAt(l.seconds))), line++ });
        channels.push_back({ l.instrument ? l.name + QStringLiteral(" (recording)") : l.name, l.recording, l.color, AudioClip, !l.muted });
    }
    if (patterns.size() > 999 || line > LAST_TRACK + 1) { if (error) *error = QStringLiteral("The song is too large for this format: at most 999 patterns and 199 lines."); return false; }
    std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.start < b.start; });
    file.channels = int(channels.size());

    text(Version, QStringLiteral("11.1.1"));
    value(Tempo, uint32_t(std::lround(song.bpm * 1000)));
    value(Numerator, uint32_t(song.meter.beats));
    value(Denominator, uint32_t(song.meter.unit));
    text(Title, song.title);
    for (size_t k = 0; k < patterns.size(); ++k) {
        QByteArray d;
        for (const Note& n : patterns[k].notes) {
            append(d, uint32_t(n.start), 4);
            append(d, 0x4000 | (n.slide ? 8 : 0), 2);
            append(d, uint32_t(patterns[k].channel), 2);
            append(d, uint32_t(n.length), 4);
            append(d, uint32_t(n.key), 2);
            append(d, 0, 2);
            for (const int b : { 120, 0, 64, 0, 64, std::clamp(int(std::lround(n.velocity * 128)), 1, 128), 128, 128 }) append(d, uint32_t(b), 1);
        }
        value(NewPattern, uint32_t(k + 1));
        data(Notes, d);
    }
    for (size_t k = 0; k < patterns.size(); ++k) { value(NewPattern, uint32_t(k + 1)); text(PatternName, patterns[k].name); }
    for (size_t k = 0; k < channels.size(); ++k) {
        const ChannelOut& c = channels[k];
        value(NewChannel, uint32_t(k));
        value(ChannelType, uint32_t(c.type));
        value(ChannelOn, c.on);
        value(MixerSlot, 0);
        QByteArray levels;
        // Middle, level, pitch, then a filter that does nothing. Recordings have their fader in them, not that of the master
        for (const int v : { FULL / 2, c.type == AudioClip ? std::min(FULL, int(std::lround(FULL * song.level))) : USUAL, 0, 256, 0, 0 }) append(levels, uint32_t(v), 4);
        data(Levels, levels);
        if (!c.sound.isEmpty()) text(SampleFile, QDir::toNativeSeparators(c.sound));
        text(ChannelName, c.name);
        value(ChannelColor, uint32_t(c.color.red() | c.color.green() << 8 | c.color.blue() << 16));
    }
    QByteArray playlist;
    for (const Item& i : items) {
        append(playlist, uint32_t(i.start), 4);
        append(playlist, PATTERN_BASE, 2);
        append(playlist, uint32_t(i.what), 2);
        append(playlist, uint32_t(i.length), 4);
        append(playlist, uint32_t(LAST_TRACK - i.track), 2);
        append(playlist, 0, 2);
        append(playlist, 120, 2);
        append(playlist, 0x40, 2);
        for (const int b : { 64, 100, 128, 128 }) append(playlist, uint32_t(b), 1);
        append(playlist, 0xbf800000, 4);        // -1: from its beginning to its end
        append(playlist, 0xbf800000, 4);
    }
    data(Playlist, playlist);

    QSaveFile f(path);
    const QByteArray bytes = toBytes(file);
    if (!f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size() || !f.commit()) { if (error) *error = f.errorString(); return false; }
    if (notes) {
        *notes << QStringLiteral("Every track is there twice: a recording, which is what you hear, and its notes on a channel that is turned off. To go on with an instrument of FL Studio, turn the channel on and put the instrument on it.");
        *notes << QStringLiteral("Effects of buses and of the master are not in the recordings.");
        if (!song.tempos.empty()) *notes << QStringLiteral("Changes of tempo are heard in the recordings, but the project keeps the first tempo: notes that come after a change are not in time with them.");
        if (!song.markers.empty()) *notes << QStringLiteral("The names of the parts of the song are not written.");
        if (strange) *notes << QStringLiteral("Some letters do not exist in this format: they are replaced by _. If sounds are missing, choose a folder with a simpler name.");
    }
    return true;
}

} // namespace halfstar::flp
