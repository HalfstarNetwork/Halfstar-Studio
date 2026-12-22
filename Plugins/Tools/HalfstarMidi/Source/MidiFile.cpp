#include "MidiFile.h"

#include <QFile>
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
                    if (us) tempos[int(std::min(double(1 << 28), std::round(tick * scale)))] = 60000000.0 / us;
                } else if (type == 0x58 && payload.size() >= 2 && time && !time->meter.valid()) {
                    const TimeSignature meter { quint8(payload[0]), 1 << std::min(6, int(quint8(payload[1]))) };
                    if (meter.valid()) time->meter = meter;
                } else if (type == 0x03) {
                    name = QString::fromLatin1(payload);
                }
                continue;
            }
            if (b == 0xf0 || b == 0xf7) { const int skip = int(r.vlq()); r.pos += std::min(skip, int(data.size()) - r.pos); continue; }
            quint8 d1;
            if (b & 0x80) { status = b; d1 = r.u8(); } else { d1 = b; }
            const quint8 kind = status & 0xf0;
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
                constexpr double kLongest = 1 << 28;        // ticks: far more than any song
                n.start = int(std::min(kLongest, start * scale));
                n.length = std::max(1, int(std::min(kLongest, (tick - start) * scale)));
                n.key = d1;
                n.velocity = vel;
                channels[channel].push_back(n);
            }
        }
        r.pos = end;
        for (auto& [channel, notes] : channels) {
            Track track;
            std::sort(notes.begin(), notes.end(), [](auto& a, auto& b) { return a.start < b.start; });
            track.notes = std::move(notes);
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
        std::vector<Ev> evs;
        for (const Note& n : tracks[ti].notes) {
            if (n.mute) continue;
            const int rolls = std::max(1, n.roll);
            const int sub = std::max(1, n.length / rolls);
            for (int r = 0; r < rolls; ++r) {
                const quint32 s = quint32(n.start + r * sub);
                evs.push_back({ s, true, n.key, std::clamp(int(n.velocity * 127), 1, 127) });
                evs.push_back({ s + quint32(rolls > 1 ? sub * 85 / 100 : sub), false, n.key, 0 });
            }
        }
        std::stable_sort(evs.begin(), evs.end(), [](auto& a, auto& b) { return a.tick < b.tick || (a.tick == b.tick && !a.on && b.on); });
        QByteArray t;
        const QByteArray name = tracks[ti].name.toLatin1();
        putVlq(t, 0);
        t.append(char(0xff)); t.append(char(0x03)); putVlq(t, quint32(name.size())); t.append(name);
        quint32 last = 0;
        const int ch = int(ti % 16 == 9 ? 10 : ti % 16);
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
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) { if (error) *error = f.errorString(); return false; }
    f.write(out);
    return true;
}

} // namespace halfstar::midi
