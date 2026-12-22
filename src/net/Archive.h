#pragma once
// ZIP files: packs of the community, project backups
#include <QString>
#include <QStringList>

namespace halfstar::archive {

// Extracts into an empty folder. Refuses entries that would leave it, links, and archives
// that unpack to more than maxBytes.
bool extract(const QString& zip, const QString& folder, qint64 maxBytes, QString* error);
// Zips a folder (its files are under `root/` in the archive, or at its top when root is empty)
bool create(const QString& folder, const QString& root, const QString& zip, QString* error);

} // namespace halfstar::archive
