#include "Release.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>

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
    QDir(base + QStringLiteral("/launcher.old")).removeRecursively();
    QDir(base + QStringLiteral("/launcher.new")).removeRecursively();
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

static QByteArray hashOf(const QString& path) {
    QFile f(path);
    QCryptographicHash h(QCryptographicHash::Sha256);
    return f.open(QIODevice::ReadOnly) && h.addData(&f) ? h.result() : QByteArray();
}

// Inside its folder, whatever the list says
static bool plain(const QString& path) {
    return !path.isEmpty() && QDir::isRelativePath(path) && QDir::cleanPath(path) == path && !path.startsWith(QStringLiteral("..")) && !path.contains(QLatin1Char('\\')) && !path.contains(QLatin1Char(':'));
}

bool renewLauncher(const QString& base, QString* error) {
    error->clear();
    const QString app = base + QStringLiteral("/app/"), fresh = base + QStringLiteral("/launcher.new/"), old = base + QStringLiteral("/launcher.old/");
    QFile list(app + QStringLiteral("launcher/files.txt"));
    if (!list.open(QIODevice::ReadOnly)) return false;      // a version from before
    const auto fail = [&](const QString& why) { *error = why; QDir(fresh).removeRecursively(); return false; };
    const auto put = [](const QString& from, const QString& to) { return QDir().mkpath(QFileInfo(to).absolutePath()) && QFile::rename(from, to); };
    QDir(fresh).removeRecursively();
    QDir(old).removeRecursively();
    QStringList changed;
    for (const QString& line : QString::fromUtf8(list.readAll()).split(QLatin1Char('\n'))) {
        const QStringList at = line.trimmed().split(QLatin1Char('\t'));
        if (at.size() != 2) continue;
        if (!plain(at[0]) || !plain(at[1]) || at[0].startsWith(QStringLiteral("app/"))) return fail(QStringLiteral("The list of files is damaged."));
        const QByteArray wanted = hashOf(app + at[1]);
        if (wanted.isEmpty()) return fail(QStringLiteral("%1 is missing.").arg(at[1]));
        if (hashOf(base + QLatin1Char('/') + at[0]) == wanted) continue;
        // Copied first, and read again: nothing is touched before all of it is on the disk
        const QString to = fresh + at[0];
        if (!QDir().mkpath(QFileInfo(to).absolutePath()) || !QFile::copy(app + at[1], to) || hashOf(to) != wanted) return fail(QStringLiteral("%1 could not be copied.").arg(at[0]));
        changed << at[0];
    }
    if (changed.isEmpty()) return false;
    // The programs last: until then, the launcher in use still starts
    std::stable_partition(changed.begin(), changed.end(), [](const QString& f) { return !f.endsWith(QStringLiteral(".exe"), Qt::CaseInsensitive); });
    for (qsizetype i = 0; i < changed.size(); ++i) {
        const QString file = base + QLatin1Char('/') + changed[i];
        const bool before = QFileInfo::exists(file);
        if ((!before || put(file, old + changed[i])) && put(fresh + changed[i], file)) continue;
        // As it was
        if (before && !QFileInfo::exists(file)) put(old + changed[i], file);
        while (i-- > 0) {
            const QString done = base + QLatin1Char('/') + changed[i];
            QFile::remove(done);
            if (QFileInfo::exists(old + changed[i])) put(old + changed[i], done);
        }
        return fail(QStringLiteral("%1 could not be replaced.").arg(QFileInfo(file).fileName()));
    }
    QDir(fresh).removeRecursively();
    return true;
}

} // namespace halfstar::release
