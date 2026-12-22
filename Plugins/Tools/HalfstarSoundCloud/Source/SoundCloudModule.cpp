// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// SoundCloud — sends exports to the user's account (https://developers.soundcloud.com/docs/api/guide).
#include "core/Extensions.h"
#include "net/OAuthAccount.h"

#include <QFile>
#include <QFileInfo>
#include <QHttpMultiPart>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>

#ifndef HALFSTAR_SOUNDCLOUD_ID
#define HALFSTAR_SOUNDCLOUD_ID ""
#endif
#ifndef HALFSTAR_SOUNDCLOUD_SECRET
#define HALFSTAR_SOUNDCLOUD_SECRET ""
#endif

namespace halfstar {

static const QString kPlugin = QStringLiteral("HalfstarSoundCloud");

class SoundCloudTarget : public ShareTarget {
public:
    SoundCloudTarget() : m_account({ QStringLiteral("soundcloud"), QUrl(QStringLiteral("https://secure.soundcloud.com/authorize")),
                                     QUrl(QStringLiteral("https://secure.soundcloud.com/oauth/token")), {}, {}, {}, 47823, "OAuth ",
                                     [] { return own(QStringLiteral("clientId"), HALFSTAR_SOUNDCLOUD_ID); },
                                     [] { return own(QStringLiteral("clientSecret"), HALFSTAR_SOUNDCLOUD_SECRET); } }) {}

    QString id() const override { return QStringLiteral("soundcloud"); }
    QString name() const override { return QStringLiteral("SoundCloud"); }
    QString icon() const override { return QStringLiteral("cloud"); }
    bool hasPrivacy() const override { return true; }
    QString setupHint() const override {
        return own(QStringLiteral("clientId"), HALFSTAR_SOUNDCLOUD_ID).isEmpty() || own(QStringLiteral("clientSecret"), HALFSTAR_SOUNDCLOUD_SECRET).isEmpty()
            ? QStringLiteral("This copy of Halfstar Studio was built without its sign-in for SoundCloud. Its makers can add it (see Plugins/README.md).") : QString();
    }
    bool connected() const override { return m_account.connected(); }
    QString account() const override { return m_account.account(); }
    void disconnectAccount() override { m_account.signOut(); }
    void cancelConnect() override { m_account.cancelSignIn(); }

    void connectAccount(Done done) override {
        m_account.signIn([this, done](bool ok, const QString& error) {
            if (!ok) { done(false, error); return; }
            // whose account it is
            m_account.withToken(request(QStringLiteral("/me")), [this, done](QNetworkRequest r) {
                QNetworkReply* reply = m_account.network().get(r);
                QObject::connect(reply, &QNetworkReply::finished, &m_account, [this, reply, done] {
                    reply->deleteLater();
                    m_account.setAccount(QJsonDocument::fromJson(reply->readAll()).object()["username"].toString());
                    done(true, {});
                });
            }, done);
        });
    }

    void upload(const ShareJob& job, std::function<void(double)> progress, Done done) override {
        m_account.withToken(request(QStringLiteral("/tracks")), [this, job, progress, done](QNetworkRequest r) {
            auto* form = new QHttpMultiPart(QHttpMultiPart::FormDataType);
            auto field = [form](const char* name, const QString& value) {
                if (value.isEmpty()) return;
                QHttpPart part;
                part.setHeader(QNetworkRequest::ContentDispositionHeader, QStringLiteral("form-data; name=\"track[%1]\"").arg(QLatin1String(name)));
                part.setBody(value.toUtf8());
                form->append(part);
            };
            QString description = job.description;
            if (pluginOption(kPlugin, QStringLiteral("tag")).toBool()) description += (description.isEmpty() ? QString() : QStringLiteral("\n\n")) + QStringLiteral("Made with Halfstar Studio");
            field("title", job.title);
            field("description", description);
            field("genre", job.genre);
            field("sharing", job.isPrivate ? QStringLiteral("private") : QStringLiteral("public"));
            auto* file = new QFile(job.file, form);
            if (!file->open(QIODevice::ReadOnly)) { delete form; done(false, file->errorString()); return; }
            QHttpPart sound;
            sound.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/octet-stream"));
            sound.setHeader(QNetworkRequest::ContentDispositionHeader, QStringLiteral("form-data; name=\"track[asset_data]\"; filename=\"track.%1\"").arg(QFileInfo(job.file).suffix().toLower()));
            sound.setBodyDevice(file);
            form->append(sound);
            r.setTransferTimeout(0);                    // long songs on slow lines
            m_reply = m_account.network().post(r, form);
            form->setParent(m_reply);
            QNetworkReply* reply = m_reply;
            QObject::connect(reply, &QNetworkReply::uploadProgress, &m_account, [progress](qint64 sent, qint64 total) { if (total > 0) progress(double(sent) / double(total)); });
            QObject::connect(reply, &QNetworkReply::finished, &m_account, [reply, done] {
                reply->deleteLater();
                const QByteArray body = reply->readAll();
                if (reply->error() == QNetworkReply::NoError) done(true, QJsonDocument::fromJson(body).object()["permalink_url"].toString());
                else done(false, OAuthAccount::errorOf(reply, body));
            });
        }, done);
    }
    void cancel() override { if (m_reply) m_reply->abort(); }

private:
    // The user's own application, or the one of this build
    static QString own(const QString& option, const char* built) {
        const QString v = pluginOption(kPlugin, option).toString().trimmed();
        return v.isEmpty() ? QString::fromLatin1(built) : v;
    }
    static QNetworkRequest request(const QString& path) {
        QNetworkRequest r(QUrl(QStringLiteral("https://api.soundcloud.com") + path));
        r.setRawHeader("Accept", "application/json; charset=utf-8");
        r.setTransferTimeout(30000);
        return r;
    }
    OAuthAccount m_account;
    QPointer<QNetworkReply> m_reply;
};

class SoundCloudModule : public Module {
public:
    void startup() override { Extensions::get().shareTargets.push_back(std::make_unique<SoundCloudTarget>()); }
};

HALFSTAR_IMPLEMENT_MODULE(SoundCloudModule, "HalfstarSoundCloud");

} // namespace halfstar
