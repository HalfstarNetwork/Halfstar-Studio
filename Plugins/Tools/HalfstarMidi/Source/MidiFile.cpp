#include "MidiFile.h"
#include "core/Exchange.h"
#include "core/Pads.h"
#include "core/SaveFile.h"
#include "core/Section.h"

#include <QFile>
#include <QStringDecoder>
#include <algorithm>
#include <cmath>
#include <map>

namespace halfstar::midi {

namespace {

struct Reader {
    const QByteArray& d;
    int pos = 0;
    bool ok = true;
    explicit Reader(const QByteArray& data) : d(data) {}
    quint8 u8() { if (pos < 0 || pos >= d.size()) { ok = false; return 0; } return quint8(d[pos++]); }
    quint32 be(int n) { quint32 v = 0; for (int i = 0; i < n; ++i) v = (v << 8) | u8(); return v; }
    quint32 vlq() { quint32 v = 0; for (int i = 0; i < 4; ++i) { quint8 b = u8(); v = (v << 7) | (b & 0x7f); if (!(b & 0x80)) break; } return v; }
};

void putBe(QByteArray& b, quint32 v, int n) { for (int i = n - 1; i >= 0; --i) b.append(char((v >> (8 * i)) & 0xff)); }
void putVlq(QByteArray& b, quint32 v) {
    quint8 bytes[5]; int n = 0;
    bytes[n++] = v & 0x7f;
    while ((v >>= 7)) bytes[n++] = 0x80 | (v & 0x7f);
    while (n--) b.append(char(bytes[n]));
}

// The files of today are in UTF-8, the old ones in the letters of western Europe
QString text(const QByteArray& bytes) {
    QStringDecoder utf8(QStringDecoder::Utf8);
    const QString out = utf8(bytes);
    return utf8.hasError() ? QString::fromLatin1(bytes) : out;
}

} // namespace

bool read(const QString& path, std::vector<Track>& tracks, Time* time, QString* error) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) { if (error) *error = f.errorString(); return false; }
    const QByteArray data = f.readAll();
    Reader r(data);
    if (data.left(4) != "MThd") { if (error) *error = QStringLiteral("Not a MIDI file."); return false; }
    r.pos = 4;
    const quint32 hlen = r.be(4);
    r.be(2); // format
    const int ntracks = int(r.be(2));
    const int division = int(r.be(2));
    r.pos = 8 + int(std::min<quint32>(hlen, quint32(data.size())));
    if (division & 0x8000) { if (error) *error = QStringLiteral("SMPTE-timed MIDI files are not supported."); return false; }
    const double scale = double(PPQ) / std::max(1, division);
    std::map<int, double> tempos;       // by tick, from any track

    for (int t = 0; t < ntracks && r.ok && r.pos + 8 <= data.size(); ++t) {
        if (data.mid(r.pos, 4) != "MTrk") break;
        r.pos += 4;
        const quint32 len = r.be(4);
        const int end = r.pos + int(std::min<quint32>(len, quint32(data.size() - r.pos)));
        // Songs in one track (format 0) keep their instruments apart by channel
        QString name;
        std::map<int, std::vector<Note>> channels;
        std::map<int, int> programs;
        quint32 tick = 0;
        quint8 status = 0;
        std::map<int, std::vector<std::pair<quint32, float>>> open; // channel and key -> (start, velocity)
        while (r.pos < end && r.ok) {
            tick += r.vlq();
            quint8 b = r.u8();
            if (b == 0xff) {
                const quint8 type = r.u8();
                const int mlen = int(r.vlq());
                const QByteArray payload = data.mid(r.pos, mlen);
                r.pos += std::min(mlen, int(data.size()) - r.pos);
                if (type == 0x51 && payload.size() == 3) {
                    const quint32 us = (quint8(payload[0]) << 16) | (quint8(payload[1]) << 8) | quint8(payload[2]);
                    if (us) tempos[toTicks(tick * scale)] = 60000000.0 / us;
                } else if (type == 0x58 && payload.size() >= 2 && time && !time->meter.valid()) {
                    const TimeSignature meter { quint8(payload[0]), 1 << std::min(6, int(quint8(payload[1]))) };
                    if (meter.valid()) time->meter = meter;
                } else if (type == 0x03) {
                    name = text(payload);
                }
                continue;
            }
            if (b == 0xf0 || b == 0xf7) { const int skip = int(r.vlq()); r.pos += std::min(skip, int(data.size()) - r.pos); continue; }
            quint8 d1;
            if (b & 0x80) { status = b; d1 = r.u8(); } else { d1 = b; }
            const quint8 kind = status & 0xf0;
            if (kind == 0xc0) programs.emplace(status & 0x0f, d1 & 0x7f);
            if (kind == 0xc0 || kind == 0xd0) continue; // one data byte
            const quint8 d2 = r.u8();
            if (d1 > 127 || !(status & 0x80)) continue;     // damaged
            const int channel = status & 0x0f, id = channel << 8 | d1;
            if (kind == 0x90 && d2 > 0) {
                open[id].push_back({ tick, std::min(1.f, d2 / 127.f) });
            } else if (kind == 0x80 || (kind == 0x90 && d2 == 0)) {
                auto it = open.find(id);
                if (it == open.end() || it->second.empty()) continue;
                auto [start, vel] = it->second.front();
                it->second.erase(it->second.begin());
                Note n;
                n.start = toTicks(start * scale);
                n.length = std::max(1, toTicks((tick - start) * scale));
                n.key = d1;
                n.velocity = vel;
                channels[channel].push_back(n);
            }
        }
        r.pos = end;
        // Notes that nothing ends last until the end of the track
        for (const auto& [id, held] : open)
            for (const auto& [start, vel] : held) {
                Note n;
                n.start = toTicks(start * scale);
                n.length = std::max(TICKS_PER_STEP, toTicks((tick - start) * scale));
                n.key = id & 0xff;
                n.velocity = vel;
                channels[id >> 8].push_back(n);
            }
        for (auto& [channel, notes] : channels) {
            Track track;
            std::sort(notes.begin(), notes.end(), [](auto& a, auto& b) { return a.start < b.start; });
            track.notes = std::move(notes);
            track.drums = channel == 9;
            if (const auto it = programs.find(channel); it != programs.end()) track.program = it->second;
            if (channels.size() > 1) track.name = channel == 9 ? QStringLiteral("Drums") : QStringLiteral("%1 %2").arg(name.isEmpty() ? QStringLiteral("Channel") : name).arg(channel + 1);
            else track.name = name.isEmpty() ? QStringLiteral("MIDI %1").arg(tracks.size() + 1) : name;
            tracks.push_back(std::move(track));
        }
    }
    if (tracks.empty()) { if (error) *error = QStringLiteral("This MIDI file contains no notes."); return false; }
    if (time)
        for (const auto& [tick, bpm] : tempos) {
            // Played by hand, a file may change its tempo all the time: what cannot be heard is left out
            const double before = time->tempos.empty() ? time->bpm : time->tempos.back().bpm;
            if (before > 0 && std::abs(bpm - before) < before * 0.002) continue;
            if (tick == 0 || time->bpm <= 0) time->bpm = bpm;
            else time->tempos.push_back({ tick, std::clamp(bpm, MIN_BPM, MAX_BPM), false });
        }
    return true;
}

void toProject(Project& p, const std::vector<Track>& tracks, const Time& time, const QString& name) {
    if (p.clips.empty()) {
        if (time.meter.valid()) section::setMeter(p, time.meter);
        if (time.bpm > 0) { p.bpm = std::clamp(time.bpm, MIN_BPM, MAX_BPM); p.tempos = time.tempos; }
    }
    // The families of General MIDI, eight instruments each
    static const char* families[] = { "Piano", "Bell", "Organ", "Guitar", "Bass", "Strings", "Strings", "Brass", "Lead", "Flute", "Lead", "Pad", "Pad", "Guitar", "Kalimba", "Pad" };
    const auto kits = pads::kits();
    for (const Track& t : tracks) {
        if (t.notes.empty()) continue;
        const QString own = (t.name.trimmed().isEmpty() ? name : t.name.trimmed()).left(24);
        const bool drums = t.drums && !kits.isEmpty();
        halfstar::Track& track = p.addTrack(TrackKind::Instrument, drums ? InstrumentType::DrumPads : InstrumentType::Synth, own);
        track.params = defaultValues(instrumentParams(track.type));
        if (drums) pads::loadKit(track, kits.first().plugin);
        else exchange::playInstead(track, t.program < 0 ? own : t.program == 4 || t.program == 5 ? QStringLiteral("Electric piano") : QLatin1String(families[t.program / 8]));
        const int id = track.id;
        int end = p.meter.barTicks();
        for (const Note& n : t.notes) end = std::max(end, n.start + n.length);
        end = p.meter.roundUp(end);
        std::vector<Note> notes = t.notes;
        if (drums) for (Note& n : notes) {       // the other kick, and cymbals that have no pad
            if (n.key == 35) n.key = 36;
            if (n.key == 52 || n.key == 55 || n.key == 57) n.key = 49;
            if (n.key == 53 || n.key == 59) n.key = 51;
        }
        p.pattern(p.addNoteClip(id, 0, end).patternId)->notes = std::move(notes);
    }
    ++p.structureVersion;
}

bool write(const QString& path, const std::vector<Track>& tracks, const Time& time, QString* error) {
    QByteArray out;
    out.append("MThd");
    putBe(out, 6, 4);
    putBe(out, 1, 2);
    putBe(out, quint32(tracks.size() + 1), 2);
    putBe(out, PPQ, 2);
    // Tempo track
    {
        QByteArray t;
        const TimeSignature meter = time.meter.valid() ? time.meter : TimeSignature {};
        putVlq(t, 0);
        t.append(char(0xff)); t.append(char(0x58)); t.append(char(4));
        t.append(char(meter.beats)); t.append(char(meter.unit == 8 ? 3 : 2)); t.append(char(24 * meter.pulseTicks() / PPQ)); t.append(char(8));
        int last = 0;
        const auto tempo = [&](int tick, double bpm) {
            putVlq(t, quint32(tick - last));
            last = tick;
            t.append(char(0xff)); t.append(char(0x51)); t.append(char(3));
            putBe(t, quint32(std::lround(60000000.0 / std::max(4.0, bpm))), 3);
        };
        const TempoMap map(time.bpm > 0 ? time.bpm : 120, time.tempos);
        if (time.tempos.empty() || time.tempos.front().tick > 0) tempo(0, map.bpmAt(0));
        for (size_t i = 0; i < time.tempos.size(); ++i) {
            const TempoPoint& p = time.tempos[i];
            // MIDI files have no glides: small steps
            const int end = p.glide && i + 1 < time.tempos.size() ? time.tempos[i + 1].tick : p.tick + 1;
            for (int at = p.tick; at < end; at += TICKS_PER_STEP) tempo(at, map.bpmAt(at));
        }
        putVlq(t, 0);
        t.append(char(0xff)); t.append(char(0x2f)); t.append(char(0));
        out.append("MTrk");
        putBe(out, quint32(t.size()), 4);
        out.append(t);
    }
    for (size_t ti = 0; ti < tracks.size(); ++ti) {
        struct Ev { quint32 tick; bool on; int key; int vel; };
        struct Hit { int from, to, key, strength; };
        std::vector<Hit> hits;
        std::vector<Ev> evs;
        for (const Note& n : tracks[ti].notes) {
            if (n.mute) continue;
            const int rolls = std::max(1, n.roll);
            const int sub = std::max(1, n.length / rolls);
            for (int r = 0; r < rolls; ++r) {
                const int from = n.start + r * sub;
                hits.push_back({ from, from + (rolls > 1 ? std::max(1, sub * 85 / 100) : sub), n.key, std::clamp(int(std::lround(n.velocity * 127)), 1, 127) });
            }
        }
        // In such a file, nothing says which of two notes of the same key ends: the first one ends when
        // the second begins. Of two that begin together, the longest is kept
        std::stable_sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) { return a.key != b.key ? a.key < b.key : a.from != b.from ? a.from < b.from : a.to > b.to; });
        for (size_t i = 0; i < hits.size(); ++i) {
            const bool same = i && hits[i].key == hits[i - 1].key;
            if (same && hits[i].from == hits[i - 1].from) { hits[i].to = hits[i - 1].to; continue; }
            size_t next = i + 1;
            while (next < hits.size() && hits[next].key == hits[i].key && hits[next].from == hits[i].from) ++next;
            const int to = next < hits.size() && hits[next].key == hits[i].key ? std::min(hits[i].to, hits[next].from) : hits[i].to;
            evs.push_back({ quint32(hits[i].from), true, hits[i].key, hits[i].strength });
            evs.push_back({ quint32(to), false, hits[i].key, 0 });
        }
        std::stable_sort(evs.begin(), evs.end(), [](auto& a, auto& b) { return a.tick < b.tick || (a.tick == b.tick && !a.on && b.on); });
        QByteArray t;
        const QByteArray name = tracks[ti].name.toUtf8();
        putVlq(t, 0);
        t.append(char(0xff)); t.append(char(0x03)); putVlq(t, quint32(name.size())); t.append(name);
        quint32 last = 0;
        // Channel 10 is for drums, and only for them
        const int ch = tracks[ti].drums ? 9 : int(ti % 15 < 9 ? ti % 15 : ti % 15 + 1);
        for (auto& e : evs) {
            putVlq(t, e.tick - last);
            last = e.tick;
            t.append(char((e.on ? 0x90 : 0x80) | ch));
            t.append(char(std::clamp(e.key, 0, 127)));
            t.append(char(e.on ? e.vel : 64));
        }
        putVlq(t, 0);
        t.append(char(0xff)); t.append(char(0x2f)); t.append(char(0));
        out.append("MTrk");
        putBe(out, quint32(t.size()), 4);
        out.append(t);
    }
    return saveFile(path, out, error);
}

} // namespace halfstar::midi
