#include "Archive.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>

#include <miniz.h>

namespace halfstar::archive {

// miniz reads and writes through QFile, so any path works on Windows too
static size_t readAt(void* f, mz_uint64 at, void* buf, size_t n) {
    auto* file = static_cast<QFile*>(f);
    return file->seek(qint64(at)) ? size_t(std::max<qint64>(0, file->read(static_cast<char*>(buf), qint64(n)))) : 0;
}
static size_t writeAt(void* f, mz_uint64 at, const void* buf, size_t n) {
    auto* file = static_cast<QFile*>(f);
    if (!file->seek(qint64(at))) return 0;
    // A disk that is nearly full takes a part of it, and only says so at the next one
    size_t done = 0;
    while (done < n) {
        const qint64 now = file->write(static_cast<const char*>(buf) + done, qint64(n - done));
        if (now <= 0) break;
        done += size_t(now);
    }
    return done;
}

static bool safeName(const QString& name) {
    if (name.isEmpty() || name.startsWith(QLatin1Char('/')) || name.contains(QLatin1Char('\\')) || name.contains(QLatin1Char(':')) || name.contains(QChar(0))) return false;
    static const QRegularExpression device(QStringLiteral("^(con|prn|aux|nul|com\\d|lpt\\d)(\\..*)?$"), QRegularExpression::CaseInsensitiveOption);
    for (const QString& part : name.split(QLatin1Char('/'), Qt::SkipEmptyParts))
        if (part == QStringLiteral("..") || part == QStringLiteral(".") || device.match(part).hasMatch()) return false;
    return true;
}

bool extract(const QString& zip, const QString& folder, qint64 maxBytes, QString* error) {
    auto fail = [&](const QString& why) { if (error) *error = why; return false; };
    QFile in(zip);
    if (!in.open(QIODevice::ReadOnly)) return fail(in.errorString());
    mz_zip_archive z {};
    z.m_pRead = readAt;
    z.m_pIO_opaque = &in;
    if (!mz_zip_reader_init(&z, mz_uint64(in.size()), 0)) return fail(QStringLiteral("This is not a ZIP file."));
    struct End { mz_zip_archive* z; ~End() { mz_zip_reader_end(z); } } end { &z };
    const mz_uint count = mz_zip_reader_get_num_files(&z);
    if (count > 20000) return fail(QStringLiteral("Too many files in the archive."));
    qint64 total = 0;
    for (mz_uint i = 0; i < count; ++i) {
        mz_zip_archive_file_stat st;
        if (!mz_zip_reader_file_stat(&z, i, &st)) return fail(QStringLiteral("The archive is damaged."));
        total += qint64(st.m_uncomp_size);
        const bool link = ((st.m_external_attr >> 16) & 0170000) == 0120000;
        if (!safeName(QString::fromUtf8(st.m_filename)) || link) return fail(QStringLiteral("The archive holds a file with an unsafe name."));
    }
    if (total > maxBytes) return fail(QStringLiteral("The archive is too large."));
    for (mz_uint i = 0; i < count; ++i) {
        mz_zip_archive_file_stat st;
        mz_zip_reader_file_stat(&z, i, &st);
        const QString path = QDir(folder).filePath(QString::fromUtf8(st.m_filename));
        if (mz_zip_reader_is_file_a_directory(&z, i)) { QDir().mkpath(path); continue; }
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile out(path);
        if (!out.open(QIODevice::WriteOnly)) return fail(out.errorString());
        // the size announced is the size written, so the limit above holds
        const bool whole = mz_zip_reader_extract_to_callback(&z, i, writeAt, &out, 0);
        if (!out.flush() || out.error() != QFileDevice::NoError) return fail(out.errorString());      // the disk is full
        if (!whole || out.size() != qint64(st.m_uncomp_size)) return fail(QStringLiteral("The archive is damaged."));
    }
    return true;
}

bool create(const QString& folder, const QString& root, const QString& zip, QString* error) {
    auto fail = [&](const QString& why) { if (error) *error = why; QFile::remove(zip); return false; };
    QFile out(zip);
    if (!out.open(QIODevice::ReadWrite | QIODevice::Truncate)) return fail(out.errorString());
    mz_zip_archive z {};
    z.m_pWrite = writeAt;
    z.m_pRead = readAt;
    z.m_pIO_opaque = &out;
    if (!mz_zip_writer_init(&z, 0)) return fail(QStringLiteral("The archive could not be created."));
    const QDir base(folder);
    bool ok = true;
    QString why;
    QDirIterator it(folder, QDir::Files | QDir::Hidden | QDir::NoSymLinks, QDirIterator::Subdirectories);
    while (ok && it.hasNext()) {
        QFile in(it.next());
        if (!in.open(QIODevice::ReadOnly)) { ok = false; why = in.errorString(); break; }
        const QByteArray name = ((root.isEmpty() ? QString() : root + QLatin1Char('/')) + base.relativeFilePath(in.fileName())).toUtf8();
        // sounds hardly shrink: speed matters more
        ok = mz_zip_writer_add_read_buf_callback(&z, name.constData(), readAt, &in, mz_uint64(in.size()), nullptr, nullptr, 0, MZ_BEST_SPEED, nullptr, 0, nullptr, 0);
    }
    ok = ok && mz_zip_writer_finalize_archive(&z);
    mz_zip_writer_end(&z);
    ok = ok && out.flush() && out.error() == QFileDevice::NoError;
    return ok || fail(why.isEmpty() ? QStringLiteral("The archive could not be written.") : why);
}

} // namespace halfstar::archive
