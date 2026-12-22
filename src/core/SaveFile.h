#pragma once
#include <QByteArray>
#include <QString>

namespace halfstar {

// Writes a whole file, or nothing: with a full disk or a power cut, what was there stays as it was.
// Use this and not QSaveFile: it says that all is well when the end of a small file did not fit
bool saveFile(const QString& path, const QByteArray& content, QString* error = nullptr);

} // namespace halfstar
