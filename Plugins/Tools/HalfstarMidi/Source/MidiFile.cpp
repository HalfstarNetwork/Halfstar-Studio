#include "MidiFile.h"

#include <QFile>
#include <algorithm>
#include <map>

namespace halfstar::midi {

namespace {

struct Reader {
    const QByteArray& d;
    int pos = 0;
    bool ok = true;
    explicit Reader(const QByteArray& data) : d(data) {}
    quint8 u8() { if (pos >= d.size()) { ok = false; return 0; } return quint8(d[pos++]); }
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

bool read(const QString& path, std::vector<Track>& tracks, double* bpm, QString* error) {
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
    r.pos = 8 + int(hlen);
    if (division & 0x8000) { if (error) *error = QStringLiteral("SMPTE-timed MIDI files are not supported."); return false; }
    const double scale = double(PPQ) / std::max(1, division);
    bool tempoSet = false;

    for (int t = 0; t < ntracks && r.ok && r.pos + 8 <= data.size(); ++t) {
        if (data.mid(r.pos, 4) != "MTrk") break;
        r.pos += 4;
        const int len = int(r.be(4));
        const int end = std::min(int(data.size()), r.pos + len);
        Track track;
        quint32 tick = 0;
        quint8 status = 0;
        std::map<int, std::vector<std::pair<quint32, float>>> open; // key -> (start, velocity)
        while (r.pos < end && r.ok) {
            tick += r.vlq();
            quint8 b = r.u8();
            if (b == 0xff) {
                const quint8 type = r.u8();
                const int mlen = int(r.vlq());
                const QByteArray payload = data.mid(r.pos, mlen);
                r.pos += mlen;
                if (type == 0x51 && mlen == 3 && bpm && !tempoSet) {
                    const quint32 us = (quint8(payload[0]) << 16) | (quint8(payload[1]) << 8) | quint8(payload[2]);
                    if (us) { *bpm = 60000000.0 / us; tempoSet = true; }
                } else if (type == 0x03) {
                    track.name = QString::fromLatin1(payload);
                }
                continue;
            }
            if (b == 0xf0 || b == 0xf7) { r.pos += int(r.vlq()); continue; }
            quint8 d1;
            if (b & 0x80) { status = b; d1 = r.u8(); } else { d1 = b; }
            const quint8 kind = status & 0xf0;
            if (kind == 0xc0 || kind == 0xd0) continue; // one data byte
            const quint8 d2 = r.u8();
            if (kind == 0x90 && d2 > 0) {
                open[d1].push_back({ tick, d2 / 127.f });
            } else if (kind == 0x80 || (kind == 0x90 && d2 == 0)) {
                auto it = open.find(d1);
                if (it == open.end() || it->second.empty()) continue;
                auto [start, vel] = it->second.front();
                it->second.erase(it->second.begin());
                Note n;
                n.start = int(start * scale);
                n.length = std::max(1, int((tick - start) * scale));
                n.key = d1;
                n.velocity = vel;
                track.notes.push_back(n);
            }
        }
        r.pos = end;
        if (!track.notes.empty()) {
            std::sort(track.notes.begin(), track.notes.end(), [](auto& a, auto& b) { return a.start < b.start; });
            if (track.name.isEmpty()) track.name = QStringLiteral("MIDI %1").arg(tracks.size() + 1);
            tracks.push_back(track);
        }
    }
    if (tracks.empty()) { if (error) *error = QStringLiteral("This MIDI file contains no notes."); return false; }
    return true;
}

bool write(const QString& path, const std::vector<Track>& tracks, double bpm, QString* error) {
    QByteArray out;
    out.append("MThd");
    putBe(out, 6, 4);
    putBe(out, 1, 2);
    putBe(out, quint32(tracks.size() + 1), 2);
    putBe(out, PPQ, 2);
    // Tempo track
    {
        QByteArray t;
        putVlq(t, 0);
        t.append(char(0xff)); t.append(char(0x51)); t.append(char(3));
        putBe(t, quint32(60000000.0 / std::max(1.0, bpm)), 3);
        putVlq(t, 0);
        t.append(char(0xff)); t.append(char(0x58)); t.append(char(4));
        t.append(char(4)); t.append(char(2)); t.append(char(24)); t.append(char(8));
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
