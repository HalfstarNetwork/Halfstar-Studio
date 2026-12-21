#include "Release.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace halfstar::release {

Release parse(const QByteArray& json, const QString& assetName) {
    Release r;
    const QJsonObject o = QJsonDocument::fromJson(json).object();
    r.version = QVersionNumber::fromString(o["tag_name"].toString().remove(QLatin1Char('v')));
    for (const auto& a : o["assets"].toArray()) {
        const QJsonObject asset = a.toObject();
        if (asset["name"].toString() != assetName) continue;
        r.url = asset["browser_download_url"].toString();
        r.size = qint64(asset["size"].toDouble());
        const QString digest = asset["digest"].toString();
        if (digest.startsWith(QStringLiteral("sha256:"))) r.sha256 = digest.mid(7).toLatin1().toLower();
    }
    return r;
}

bool intact(const Release& release, const QByteArray& archive) {
    if (archive.isEmpty() || (release.size > 0 && archive.size() != release.size)) return false;
    return release.sha256.isEmpty() || QCryptographicHash::hash(archive, QCryptographicHash::Sha256).toHex() == release.sha256;
}

void recover(const QString& base) {
    const QString app = base + QStringLiteral("/app"), old = base + QStringLiteral("/app.old");
    if (!QFileInfo::exists(app) && QFileInfo::exists(old)) QDir().rename(old, app);
}

bool swap(const QString& base, QString* error) {
    const QString app = base + QStringLiteral("/app"), fresh = base + QStringLiteral("/app.new"), old = base + QStringLiteral("/app.old");
    QDir(old).removeRecursively();
    if (QFileInfo::exists(app) && !QDir().rename(app, old)) {
        *error = QStringLiteral("Close Halfstar Studio, then click Retry to finish the update.");
        return false;
    }
    if (!QDir().rename(fresh, app)) {
        QDir().rename(old, app);
        *error = QStringLiteral("Could not finish installing the update.");
        return false;
    }
    QDir(old).removeRecursively();
    return true;
}

} // namespace halfstar::release
