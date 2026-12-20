#pragma once
// Minimal zip extraction (miniz), Unicode-safe: archives are read into memory
// and files are written through Qt, so any path works on Windows.
#include <QByteArray>
#include <QString>
#include <functional>

namespace halfstar::zip {

// progress(done, total) may return false to cancel
bool extract(const QByteArray& archive, const QString& destDir,
             const std::function<bool(int, int)>& progress, QString* error);
bool extractFile(const QString& zipPath, const QString& destDir,
                 const std::function<bool(int, int)>& progress, QString* error);

} // namespace halfstar::zip
