#include "SongTags.h"
#include "Project.h"

#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QtEndian>
#include <cmath>
#include <utility>

namespace halfstar {

SongTags tagsOf(const Project& p, const QString& artist) {
    SongTags t;
    t.title = p.title;
    t.artist = artist.trimmed();
    t.bpm = p.bpm;
    if (p.scale != ScaleType::None) {
        static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        t.key = QString::fromLatin1(names[(p.scaleRoot % 12 + 12) % 12]) + (p.scale == ScaleType::Major ? QString() : QStringLiteral("m"));
    }
    QStringList lines;
    for (const LyricLine& l : p.lyrics) if (!l.heading()) lines << l.text.trimmed();
    t.lyrics = lines.join(QLatin1Char('\n')).trimmed();
    return t;
}

namespace tags {

namespace {

QByteArray big32(quint32 v) { QByteArray b(4, 0); qToBigEndian(v, b.data()); return b; }
QByteArray little32(quint32 v) { QByteArray b(4, 0); qToLittleEndian(v, b.data()); return b; }

// `head` bytes of the file, something new, then the rest of it
bool insert(const QString& path, qint64 head, const QByteArray& what, qint64 from) {
    QFile in(path);
    if (!in.open(QIODevice::ReadOnly)) return false;
    QSaveFile out(path);
    if (!out.open(QIODevice::WriteOnly)) return false;
    out.write(in.read(head));
    out.write(what);
    if (!in.seek(from)) return false;
    while (!in.atEnd()) {
        const QByteArray part = in.read(1 << 20);
        if (part.isEmpty() || out.write(part) != part.size()) return false;
    }
    in.close();
    return out.flush() && out.error() == QFileDevice::NoError && out.commit();
}

// --- MP3 ---
QByteArray utf16(const QString& s) {        // with its byte order in front
    QByteArray b("\xff\xfe", 2);
    for (const QChar c : s) { b.append(char(c.unicode() & 0xff)); b.append(char(c.unicode() >> 8)); }
    return b;
}

QByteArray frame(const char* id, const QByteArray& content) { return QByteArray(id, 4) + big32(quint32(content.size())) + QByteArray(2, 0) + content; }
QByteArray textFrame(const char* id, const QString& s) { return s.isEmpty() ? QByteArray() : frame(id, QByteArray(1, 1) + utf16(s)); }

bool writeMp3(const QString& path, const SongTags& t) {
    QByteArray frames = textFrame("TIT2", t.title) + textFrame("TPE1", t.artist) + textFrame("TKEY", t.key) + textFrame("TSSE", QStringLiteral("Halfstar Studio"));
    if (t.bpm > 0) frames += textFrame("TBPM", QString::number(std::lround(t.bpm)));
    if (!t.lyrics.isEmpty()) frames += frame("USLT", QByteArray(1, 1) + "XXX" + utf16({}) + QByteArray(2, 0) + utf16(t.lyrics));
    const quint32 n = quint32(frames.size());
    QByteArray head("ID3\x03\x00\x00", 6);
    for (int shift = 21; shift >= 0; shift -= 7) head.append(char(n >> shift & 0x7f));
    // An older tag gives way
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return false;
    const QByteArray start = f.read(10);
    f.close();
    qint64 from = 0;
    if (start.size() == 10 && start.startsWith("ID3")) from = 10 + (qint64(start[6] & 0x7f) << 21 | (start[7] & 0x7f) << 14 | (start[8] & 0x7f) << 7 | (start[9] & 0x7f));
    return insert(path, 0, head + frames, from);
}

// --- FLAC ---
bool writeFlac(const QString& path, const SongTags& t) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return false;
    const QByteArray start = f.read(42);        // "fLaC", then the description of the stream
    f.close();
    if (start.size() < 42 || !start.startsWith("fLaC") || (start[4] & 0x7f) != 0) return false;
    QByteArray list;
    quint32 count = 0;
    const auto add = [&](const char* name, const QString& value) {
        if (value.isEmpty()) return;
        const QByteArray c = QByteArray(name) + '=' + value.toUtf8();
        list += little32(quint32(c.size())) + c;
        ++count;
    };
    add("TITLE", t.title);
    add("ARTIST", t.artist);
    if (t.bpm > 0) add("BPM", QString::number(t.bpm, 'g', 6));
    add("INITIALKEY", t.key);
    add("LYRICS", t.lyrics);
    const QByteArray vendor("Halfstar Studio");
    const QByteArray block = little32(quint32(vendor.size())) + vendor + little32(count) + list;
    if (block.size() > 0xffffff) return false;
    // The last block of the header says so: it is this one when there was no other
    const bool last = start[4] & 0x80;
    QByteArray head = start;
    head[4] = 0;
    const QByteArray title = big32(quint32(block.size()) | quint32(last ? 0x84 : 0x04) << 24);
    return insert(path, 0, head + title + block, 42);
}

// --- WAV ---
bool writeWav(const QString& path, const SongTags& t) {
    QFile f(path);
    if (!f.open(QIODevice::ReadWrite)) return false;
    const QByteArray start = f.read(12);
    if (start.size() < 12 || !start.startsWith("RIFF") || start.mid(8) != "WAVE") return false;
    QByteArray list("INFO");
    for (const auto& [id, text] : { std::pair("INAM", t.title), { "IART", t.artist }, { "IKEY", t.key }, { "ISFT", QStringLiteral("Halfstar Studio") } }) {
        if (text.isEmpty()) continue;
        QByteArray s = text.toUtf8() + '\0';
        const quint32 n = quint32(s.size());
        if (s.size() % 2) s.append('\0');
        list += QByteArray(id, 4) + little32(n) + s;
    }
    const QByteArray chunk = QByteArray("LIST") + little32(quint32(list.size())) + list;
    const qint64 size = f.size();
    if (size % 2 || size + chunk.size() > 0xffffffffLL) return false;
    if (!f.seek(size) || f.write(chunk) != chunk.size() || !f.flush()) { f.resize(size); return false; }
    return f.seek(4) && f.write(little32(quint32(size + chunk.size() - 8))) == 4 && f.flush();
}

} // namespace

bool write(const QString& path, const SongTags& t) {
    const QString type = QFileInfo(path).suffix().toLower();
    if (type == QLatin1String("mp3")) return writeMp3(path, t);
    if (type == QLatin1String("flac")) return writeFlac(path, t);
    if (type == QLatin1String("wav")) return writeWav(path, t);
    return false;
}

} // namespace tags

} // namespace halfstar
