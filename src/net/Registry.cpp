#include "Registry.h"
#include "Archive.h"
#include "core/PluginManager.h"

#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTemporaryFile>
#include <memory>

namespace halfstar {

static constexpr qint64 kMaxDownload = 1024LL * 1024 * 1024, kMaxUnpacked = 3 * kMaxDownload;

Registry& Registry::instance() {
    static Registry r;
    return r;
}

QString Registry::defaultUrl() { return QStringLiteral("https://halfstarnetwork.github.io/Halfstar-Studio/registry/index.json"); }

static QString cachePath() { return QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/registry.json"); }

Registry::Registry() : m_network(new QNetworkAccessManager(this)) {
    m_network->setRedirectPolicy(QNetworkRequest::NoLessSafeRedirectPolicy);
    QFile f(cachePath());
    if (f.open(QIODevice::ReadOnly)) m_entries = parse(f.readAll(), nullptr);
}

QList<RegistryEntry> Registry::parse(const QByteArray& json, QString* error) {
    const QJsonObject root = QJsonDocument::fromJson(json).object();
    QList<RegistryEntry> out;
    if (root["format"].toString() != QStringLiteral("halfstar-registry")) {
        if (error) *error = QStringLiteral("The list could not be read.");
        return out;
    }
    static const QRegularExpression idRule(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9_-]{1,63}$")), shaRule(QStringLiteral("^[0-9a-f]{64}$"));
    auto https = [](const QString& u) { return u.isEmpty() || u.startsWith(QStringLiteral("https://")); };
    for (const auto& v : root["entries"].toArray()) {
        const QJsonObject o = v.toObject();
        RegistryEntry e;
        e.id = o["id"].toString();
        e.name = o["name"].toString(e.id);
        e.author = o["author"].toString();
        e.description = o["description"].toString();
        e.version = o["version"].toString();
        e.license = o["license"].toString();
        e.kind = o["kind"].toString(QStringLiteral("pack"));
        for (const auto& g : o["genres"].toArray()) e.genres << g.toString();
        for (const auto& g : o["platforms"].toArray()) e.platforms << g.toString();
        e.icon = o["icon"].toString();
        e.color = o["color"].toString();
        e.page = o["page"].toString();
        e.url = o["url"].toString();
        e.sha256 = o["sha256"].toString().toLower();
        e.size = qint64(o["size"].toDouble());
        e.free = o["free"].toBool(true);
        e.openSource = o["openSource"].toBool();
        // an entry that breaks a rule is left out, the others stay
        if (!idRule.match(e.id).hasMatch() || !https(e.page) || !https(e.url)) continue;
        if (e.installable() ? !shaRule.match(e.sha256).hasMatch() || e.size > kMaxDownload : e.page.isEmpty()) continue;
        out << e;
    }
    return out;
}

const RegistryEntry* Registry::find(const QString& id) const {
    for (const auto& e : m_entries) if (e.id == id) return &e;
    return nullptr;
}

void Registry::refresh() {
    if (m_loading) return;
    m_loading = true;
    m_error.clear();
    emit changed();
    QNetworkRequest r(QUrl(QSettings().value("registry/url", defaultUrl()).toString()));
    r.setTransferTimeout(20000);
    QNetworkReply* reply = m_network->get(r);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        m_loading = false;
        const QByteArray body = reply->readAll();
        QString error;
        if (reply->error() != QNetworkReply::NoError) error = QStringLiteral("The community list could not be reached. Check your connection.");
        else {
            const auto list = parse(body, &error);
            if (error.isEmpty()) {
                m_entries = list;
                QDir().mkpath(QFileInfo(cachePath()).absolutePath());
                QSaveFile f(cachePath());
                if (f.open(QIODevice::WriteOnly)) { f.write(body); f.commit(); }
            }
        }
        m_error = error;
        emit changed();
    });
}

static QString folderOf(const QString& pluginsDir, const QString& id) { return QDir(pluginsDir).filePath(id); }

QString Registry::installedVersion(const QString& id) const {
    QFile f(folderOf(PluginManager::userPluginsDir(), id) + QStringLiteral("/") + id + QStringLiteral(".hsplugin"));
    if (!f.open(QIODevice::ReadOnly)) return {};
    return QJsonDocument::fromJson(f.readAll()).object()["Version"].toString(QStringLiteral("0"));
}

double Registry::progress(const QString& id) const { return m_progress.value(id, -1.0); }

bool Registry::installArchive(const RegistryEntry& e, const QString& zip, const QString& pluginsDir, QString* error) {
    auto fail = [&](const QString& why) { if (error) *error = why; return false; };
    QFile f(zip);
    if (!f.open(QIODevice::ReadOnly)) return fail(f.errorString());
    QCryptographicHash hash(QCryptographicHash::Sha256);
    hash.addData(&f);
    f.close();
    if (QString::fromLatin1(hash.result().toHex()) != e.sha256) return fail(QStringLiteral("The file received is not the one that was reviewed. Nothing was installed."));

    QDir().mkpath(pluginsDir);
    // same disk as the destination, so the last step is a simple move
    QTemporaryDir temp(pluginsDir + QStringLiteral("/.install-XXXXXX"));
    if (!temp.isValid()) return fail(temp.errorString());
    if (!archive::extract(zip, temp.path(), kMaxUnpacked, error)) return false;
    // the plugin is at the top of the archive, or in one folder
    QString source;
    for (const QString& dir : { temp.path(), temp.path() + QLatin1Char('/') + e.id })
        if (QFileInfo::exists(dir + QLatin1Char('/') + e.id + QStringLiteral(".hsplugin"))) source = dir;
    if (source.isEmpty()) return fail(QStringLiteral("The archive does not hold the plugin “%1”.").arg(e.id));
    QFile d(source + QLatin1Char('/') + e.id + QStringLiteral(".hsplugin"));
    if (!d.open(QIODevice::ReadOnly)) return fail(d.errorString());
    const QJsonObject o = QJsonDocument::fromJson(d.readAll()).object();
    d.close();
    if (o["Name"].toString() != e.id) return fail(QStringLiteral("The plugin has another name than in the list."));
    // a pack is files only: what runs code has to be listed as a plugin
    if (e.kind == QStringLiteral("pack")) {
        if (o["Type"].toString(QStringLiteral("Content")) != QStringLiteral("Content")) return fail(QStringLiteral("This pack holds a program, which packs may not."));
        QDirIterator it(source, QDir::Files, QDirIterator::Subdirectories);
        static const QStringList programs = { "exe", "dll", "vst3", "so", "dylib", "bat", "cmd", "ps1", "msi", "sh", "com", "scr", "js", "vbs", "lnk", "qml", "mjs" };
        while (it.hasNext()) if (programs.contains(QFileInfo(it.next()).suffix().toLower())) return fail(QStringLiteral("This pack holds a program, which packs may not."));
    }
    const QString target = folderOf(pluginsDir, e.id), old = target + QLatin1String(PluginManager::kReplaced);
    QDir(old).removeRecursively();
    const bool existed = QFileInfo::exists(target);
    if (existed && !QDir().rename(target, old)) return fail(QStringLiteral("The version already installed is in use. Restart Halfstar Studio and try again."));
    bool moved = QDir().rename(source, target);
    if (!moved) {
        if (existed) QDir().rename(old, target);
        return fail(QStringLiteral("The files could not be moved to your plugins folder."));
    }
    QDir(old).removeRecursively();
    return true;
}

void Registry::install(const QString& id, Done done) {
    const RegistryEntry* found = find(id);
    if (!found || !found->installable()) { done(false, QStringLiteral("This plugin is no longer in the list.")); return; }
    if (m_progress.contains(id)) return;
    const RegistryEntry e = *found;
    auto file = std::make_shared<QTemporaryFile>();
    if (!file->open()) { done(false, file->errorString()); return; }
    m_progress[id] = 0;
    emit changed();
    QNetworkRequest r { QUrl(e.url) };
    r.setTransferTimeout(60000);
    QNetworkReply* reply = m_network->get(r);
    connect(reply, &QNetworkReply::readyRead, this, [reply, file] {
        file->write(reply->readAll());
        if (file->size() > kMaxDownload) reply->abort();
    });
    connect(reply, &QNetworkReply::downloadProgress, this, [this, id](qint64 got, qint64 total) {
        const double p = total > 0 ? double(got) / double(total) : 0;
        if (p - m_progress.value(id) > 0.01) { m_progress[id] = p; emit changed(); }
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, file, e, done] {
        reply->deleteLater();
        m_progress.remove(e.id);
        QString error;
        bool ok = false;
        if (reply->error() != QNetworkReply::NoError) error = QStringLiteral("The download failed: %1").arg(reply->errorString());
        else {
            file->write(reply->readAll());
            file->close();
            ok = installArchive(e, file->fileName(), PluginManager::userPluginsDir(), &error);
        }
        emit changed();
        done(ok, ok ? QStringLiteral("%1 is installed.").arg(e.name) : error);
    });
}

bool Registry::uninstall(const QString& id, QString* error) {
    const QString dir = folderOf(PluginManager::userPluginsDir(), id);
    if (id.isEmpty() || installedVersion(id).isEmpty()) return false;
    // Set aside first: Windows keeps the files of a plugin that is running, and what is left of it
    // must neither be loaded nor look installed. It is deleted when Halfstar Studio starts again
    const QString removed = dir + QLatin1String(PluginManager::kRemoved);
    QDir(removed).removeRecursively();
    const bool ok = QDir().rename(dir, removed);
    if (ok) QDir(removed).removeRecursively();
    else if (error) *error = QStringLiteral("Some files are in use. Restart Halfstar Studio and try again.");
    emit changed();
    return ok;
}

} // namespace halfstar
