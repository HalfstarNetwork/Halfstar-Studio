#include "Zip.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

#include "miniz.h"

namespace halfstar::zip {

bool extract(const QByteArray& archive, const QString& destDir,
             const std::function<bool(int, int)>& progress, QString* error) {
    mz_zip_archive zip {};
    if (!mz_zip_reader_init_mem(&zip, archive.constData(), size_t(archive.size()), 0)) {
        if (error) *error = QStringLiteral("The archive is damaged.");
        return false;
    }
    const int count = int(mz_zip_reader_get_num_files(&zip));
    const QString root = QDir::cleanPath(QFileInfo(destDir).absoluteFilePath());
    bool ok = true;
    for (int i = 0; i < count && ok; ++i) {
        mz_zip_archive_file_stat st;
        if (!mz_zip_reader_file_stat(&zip, mz_uint(i), &st)) { ok = false; break; }
        const QString name = QString::fromUtf8(st.m_filename);
        const QString target = QDir::cleanPath(root + QLatin1Char('/') + name);
        // Refuse entries that would escape the destination ("zip slip")
        if (!target.startsWith(root + QLatin1Char('/')) && target != root) { ok = false; break; }
        if (mz_zip_reader_is_file_a_directory(&zip, mz_uint(i))) {
            QDir().mkpath(target);
        } else {
            QDir().mkpath(QFileInfo(target).absolutePath());
            size_t size = 0;
            void* data = mz_zip_reader_extract_to_heap(&zip, mz_uint(i), &size, 0);
            if (!data) { ok = false; break; }
            QFile f(target);
            ok = f.open(QIODevice::WriteOnly | QIODevice::Truncate) && f.write(static_cast<const char*>(data), qint64(size)) == qint64(size);
            mz_free(data);
        }
        if (progress && !progress(i + 1, count)) { ok = false; if (error) *error = QStringLiteral("Cancelled."); }
    }
    mz_zip_reader_end(&zip);
    if (!ok && error && error->isEmpty()) *error = QStringLiteral("Could not extract the files (is the disk full?).");
    return ok;
}

bool extractFile(const QString& zipPath, const QString& destDir,
                 const std::function<bool(int, int)>& progress, QString* error) {
    QFile f(zipPath);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error) *error = f.errorString();
        return false;
    }
    return extract(f.readAll(), destDir, progress, error);
}

} // namespace halfstar::zip
