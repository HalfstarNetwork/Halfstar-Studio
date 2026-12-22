// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Google Drive — sends exports and project backups to a folder of the user's Drive. The
// "drive.file" permission only covers the files this plugin created.
#include "core/Extensions.h"
#include "net/OAuthAccount.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>

#ifndef HALFSTAR_GOOGLE_ID
#define HALFSTAR_GOOGLE_ID ""
#endif
#ifndef HALFSTAR_GOOGLE_SECRET
#define HALFSTAR_GOOGLE_SECRET ""
#endif

namespace halfstar {

static const QString kPlugin = QStringLiteral("HalfstarGoogleDrive");
static const QString kApi = QStringLiteral("https://www.googleapis.com");

class GoogleDriveTarget : public ShareTarget {
public:
    GoogleDriveTarget() : m_account({ QStringLiteral("googledrive"), QUrl(QStringLiteral("https://accounts.google.com/o/oauth2/v2/auth")),
                                      QUrl(QStringLiteral("https://oauth2.googleapis.com/token")), QUrl(QStringLiteral("https://oauth2.googleapis.com/revoke")),
                                      QStringLiteral("https://www.googleapis.com/auth/drive.file"),
                                      { { QStringLiteral("access_type"), QStringLiteral("offline") }, { QStringLiteral("prompt"), QStringLiteral("consent") } }, 0, "Bearer ",
                                      [] { return own(QStringLiteral("clientId"), HALFSTAR_GOOGLE_ID); },
                                      [] { return own(QStringLiteral("clientSecret"), HALFSTAR_GOOGLE_SECRET); } }) {}

    QString id() const override { return QStringLiteral("googledrive"); }
    QString name() const override { return QStringLiteral("Google Drive"); }
    QString icon() const override { return QStringLiteral("cloud"); }
    bool takesProjects() const override { return true; }
    QString setupHint() const override {
        return own(QStringLiteral("clientId"), HALFSTAR_GOOGLE_ID).isEmpty()
            ? QStringLiteral("This copy of Halfstar Studio was built without its sign-in for Google. Its makers can add it (see Plugins/README.md).") : QString();
    }
    bool connected() const override { return m_account.connected(); }
    QString account() const override { return m_account.account(); }
    void disconnectAccount() override { m_account.signOut(); }
    void cancelConnect() override { m_account.cancelSignIn(); }

    void connectAccount(Done done) override {
        m_account.signIn([this, done](bool ok, const QString& error) {
            if (!ok) { done(false, error); return; }
            call("GET", QUrl(kApi + QStringLiteral("/drive/v3/about?fields=user(emailAddress)")), {}, [this, done](bool, const QJsonObject& o, const QString&) {
                m_account.setAccount(o["user"].toObject()["emailAddress"].toString());
                done(true, {});
            });
        });
    }

    void upload(const ShareJob& job, std::function<void(double)> progress, Done done) override {
        m_cancelled = false;
        withFolder([this, job, progress, done](const QString& folder, const QString& error) {
            if (folder.isEmpty()) { done(false, error); return; }
            // Resumable upload: the first request gives the address to send the file to
            const QFileInfo fi(job.file);
            const QString suffix = fi.suffix().toLower();
            const QString type = suffix == QStringLiteral("zip") ? QStringLiteral("application/zip") : suffix == QStringLiteral("mp3") ? QStringLiteral("audio/mpeg") : QStringLiteral("audio/wav");
            QJsonObject meta { { "name", QStringLiteral("%1.%2").arg(job.title.isEmpty() ? fi.completeBaseName() : job.title, suffix) }, { "parents", QJsonArray { folder } } };
            if (!job.description.isEmpty()) meta["description"] = job.description;
            QNetworkRequest r(QUrl(kApi + QStringLiteral("/upload/drive/v3/files?uploadType=resumable&fields=id,webViewLink")));
            r.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json; charset=UTF-8"));
            r.setRawHeader("X-Upload-Content-Type", type.toLatin1());
            r.setRawHeader("X-Upload-Content-Length", QByteArray::number(fi.size()));
            r.setTransferTimeout(30000);
            m_account.withToken(r, [this, meta, job, type, progress, done](QNetworkRequest signedRequest) {
                QNetworkReply* start = m_account.network().post(signedRequest, QJsonDocument(meta).toJson(QJsonDocument::Compact));
                QObject::connect(start, &QNetworkReply::finished, &m_account, [this, start, job, type, progress, done] {
                    start->deleteLater();
                    const QUrl address = QUrl(QString::fromLatin1(start->rawHeader("Location")));
                    if (start->error() != QNetworkReply::NoError || address.scheme() != QStringLiteral("https")) { done(false, OAuthAccount::errorOf(start, start->readAll())); return; }
                    if (m_cancelled) { done(false, QStringLiteral("Cancelled.")); return; }
                    auto* file = new QFile(job.file);
                    if (!file->open(QIODevice::ReadOnly)) { done(false, file->errorString()); delete file; return; }
                    QNetworkRequest put(address);
                    put.setHeader(QNetworkRequest::ContentTypeHeader, type);
                    m_reply = m_account.network().put(put, file);
                    file->setParent(m_reply);
                    QNetworkReply* reply = m_reply;
                    QObject::connect(reply, &QNetworkReply::uploadProgress, &m_account, [progress](qint64 sent, qint64 total) { if (total > 0) progress(double(sent) / double(total)); });
                    QObject::connect(reply, &QNetworkReply::finished, &m_account, [reply, done] {
                        reply->deleteLater();
                        const QByteArray body = reply->readAll();
                        if (reply->error() == QNetworkReply::NoError) done(true, QJsonDocument::fromJson(body).object()["webViewLink"].toString());
                        else done(false, OAuthAccount::errorOf(reply, body));
                    });
                });
            }, done);
        });
    }
    void cancel() override { m_cancelled = true; if (m_reply) m_reply->abort(); }

private:
    static QString own(const QString& option, const char* built) {
        const QString v = pluginOption(kPlugin, option).toString().trimmed();
        return v.isEmpty() ? QString::fromLatin1(built) : v;
    }
    using Answer = std::function<void(bool ok, const QJsonObject& o, const QString& error)>;
    void call(const QByteArray& verb, const QUrl& url, const QJsonObject& body, Answer answer) {
        QNetworkRequest r(url);
        r.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json; charset=UTF-8"));
        r.setTransferTimeout(30000);
        m_account.withToken(r, [this, verb, body, answer](QNetworkRequest signedRequest) {
            QNetworkReply* reply = verb == "GET" ? m_account.network().get(signedRequest) : m_account.network().post(signedRequest, QJsonDocument(body).toJson(QJsonDocument::Compact));
            QObject::connect(reply, &QNetworkReply::finished, &m_account, [reply, answer] {
                reply->deleteLater();
                const QByteArray data = reply->readAll();
                const bool ok = reply->error() == QNetworkReply::NoError;
                answer(ok, QJsonDocument::fromJson(data).object(), ok ? QString() : OAuthAccount::errorOf(reply, data));
            });
        }, [answer](bool, const QString& error) { answer(false, {}, error); });
    }
    // Id of the folder named in the options, created the first time
    void withFolder(std::function<void(const QString& id, const QString& error)> use) {
        QString name = pluginOption(kPlugin, QStringLiteral("folder")).toString().trimmed();
        if (name.isEmpty()) name = QStringLiteral("Halfstar Studio");
        const QString type = QStringLiteral("application/vnd.google-apps.folder");
        QString quoted = name;
        quoted.replace(QLatin1Char('\\'), QStringLiteral("\\\\")).replace(QLatin1Char('\''), QStringLiteral("\\'"));
        QUrl url(kApi + QStringLiteral("/drive/v3/files"));
        QUrlQuery q;
        q.addQueryItem(QStringLiteral("fields"), QStringLiteral("files(id)"));
        q.addQueryItem(QStringLiteral("q"), QString::fromLatin1(QUrl::toPercentEncoding(QStringLiteral("name = '%1' and mimeType = '%2' and trashed = false").arg(quoted, type))));
        url.setQuery(q);
        call("GET", url, {}, [this, name, type, use](bool ok, const QJsonObject& o, const QString& error) {
            if (!ok) { use({}, error); return; }
            if (const QJsonArray files = o["files"].toArray(); !files.isEmpty()) { use(files[0].toObject()["id"].toString(), {}); return; }
            call("POST", QUrl(kApi + QStringLiteral("/drive/v3/files?fields=id")), { { "name", name }, { "mimeType", type } },
                 [use](bool, const QJsonObject& created, const QString& why) { use(created["id"].toString(), why); });
        });
    }
    OAuthAccount m_account;
    QPointer<QNetworkReply> m_reply;
    bool m_cancelled = false;
};

class GoogleDriveModule : public Module {
public:
    void startup() override { Extensions::get().shareTargets.push_back(std::make_unique<GoogleDriveTarget>()); }
};

HALFSTAR_IMPLEMENT_MODULE(GoogleDriveModule, "HalfstarGoogleDrive");

} // namespace halfstar
