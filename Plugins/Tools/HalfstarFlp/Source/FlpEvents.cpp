#include "Flp.h"

#include <QFile>

namespace halfstar::flp {

uint32_t number(const QByteArray& d, qsizetype at, int bytes) {
    uint32_t v = 0;
    for (int i = 0; i < bytes; ++i) if (at + i >= 0 && at + i < d.size()) v |= uint32_t(uint8_t(d[at + i])) << (8 * i);
    return v;
}

void append(QByteArray& d, uint32_t value, int bytes) {
    for (int i = 0; i < bytes; ++i) d.append(char(value >> (8 * i) & 0xff));
}

bool load(const QString& path, File& file, QString* error) {
    const auto refuse = [&](const QString& why) { if (error) *error = why; return false; };
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return refuse(QStringLiteral("The file could not be opened."));
    const QByteArray d = f.readAll();
    if (d.startsWith("PK")) return refuse(QStringLiteral("This is a zipped project: unzip it first, then open the .flp file inside."));
    if (!d.startsWith("FLhd") || number(d, 4, 4) != 6 || d.mid(14, 4) != "FLdt") return refuse(QStringLiteral("This is not an FL Studio project."));
    if (int16_t(number(d, 8, 2)) != 0) return refuse(QStringLiteral("This file is not a whole project (a preset or a score)."));
    file = {};
    file.channels = int(number(d, 10, 2));
    file.ppq = int(number(d, 12, 2));
    if (file.ppq < 1 || file.ppq > 10000) return refuse(QStringLiteral("The file is damaged."));
    qsizetype at = 22;
    while (at < d.size()) {
        Event e;
        e.id = uint8_t(d[at++]);
        if (e.id < 192) {
            const int size = e.id < 64 ? 1 : e.id < 128 ? 2 : 4;
            if (at + size > d.size()) return refuse(QStringLiteral("The end of the file is missing."));
            e.value = number(d, at, size);
            at += size;
        } else {
            uint64_t size = 0;
            bool more = true;
            for (int shift = 0; more && shift < 35; shift += 7) {
                if (at >= d.size()) return refuse(QStringLiteral("The end of the file is missing."));
                const uint8_t b = uint8_t(d[at++]);
                size |= uint64_t(b & 0x7f) << shift;
                more = b & 0x80;
            }
            if (more || size > uint64_t(d.size() - at)) return refuse(QStringLiteral("The end of the file is missing, or it comes from a version that is not known yet."));
            e.data = d.mid(at, qsizetype(size));
            at += qsizetype(size);
        }
        file.events.push_back(std::move(e));
    }
    return true;
}

QByteArray toBytes(const File& file) {
    QByteArray events;
    for (const Event& e : file.events) {
        events.append(char(e.id));
        if (e.id < 192) { append(events, e.value, e.id < 64 ? 1 : e.id < 128 ? 2 : 4); continue; }
        uint32_t size = uint32_t(e.data.size());
        do { events.append(char((size & 0x7f) | (size > 0x7f ? 0x80 : 0))); size >>= 7; } while (size);
        events.append(e.data);
    }
    QByteArray d("FLhd");
    append(d, 6, 4);
    append(d, 0, 2);
    append(d, uint32_t(file.channels), 2);
    append(d, uint32_t(file.ppq), 2);
    d.append("FLdt");
    append(d, uint32_t(events.size()), 4);
    return d + events;
}

} // namespace halfstar::flp
