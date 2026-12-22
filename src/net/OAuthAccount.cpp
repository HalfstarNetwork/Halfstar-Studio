#include "OAuthAccount.h"
#include "SecretStore.h"

#include <QCryptographicHash>
#include <QDesktopServices>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>
#include <QRandomGenerator>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>

namespace halfstar {

static QString randomText(int bytes) {
    QByteArray data(bytes, Qt::Uninitialized);
    QRandomGenerator::system()->generate(data.begin(), data.end());
    return QString::fromLatin1(data.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
}

OAuthAccount::OAuthAccount(Config config, QObject* parent)
    : QObject(parent), m_config(std::move(config)), m_network(new QNetworkAccessManager(this)) {}
OAuthAccount::~OAuthAccount() = default;

QString OAuthAccount::secret(const char* name) const { return SecretStore::read(QStringLiteral("oauth/%1/%2").arg(m_config.id, QLatin1String(name))); }
void OAuthAccount::setSecret(const char* name, const QString& value) const { SecretStore::write(QStringLiteral("oauth/%1/%2").arg(m_config.id, QLatin1String(name)), value); }

bool OAuthAccount::connected() const { return !secret("refresh").isEmpty(); }
QString OAuthAccount::account() const { return secret("account"); }
void OAuthAccount::setAccount(const QString& name) { setSecret("account", name); }

void OAuthAccount::signIn(Done done) {
    if (m_server) finishSignIn(false, tr("Sign-in started again."));
    m_signIn = std::move(done);
    m_server = new QTcpServer(this);
    // only this computer can answer
    if (!m_server->listen(QHostAddress::LocalHost, m_config.port)) { finishSignIn(false, tr("Port %1 is used by another program.").arg(m_config.port)); return; }
    m_redirect = QStringLiteral("http://127.0.0.1:%1/callback").arg(m_server->serverPort());
    m_verifier = randomText(48);
    m_state = randomText(18);

    connect(m_server, &QTcpServer::newConnection, this, [this] {
        while (QTcpSocket* s = m_server ? m_server->nextPendingConnection() : nullptr) {
            s->setParent(this);     // the page is sent even when the server closes first
            connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
            connect(s, &QTcpSocket::readyRead, this, [this, s] {
                if (!s->canReadLine()) { if (s->bytesAvailable() > 16384) s->abort(); return; }
                const QList<QByteArray> words = s->readLine().split(' ');
                const QUrl url(words.size() > 1 ? QString::fromLatin1(words[1]) : QString());
                auto answer = [s](const char* status, const QString& text) {
                    const QByteArray body = QStringLiteral("<!doctype html><meta charset=utf-8><title>Halfstar Studio</title><body style='font:16px system-ui;background:#26272b;color:#e6e7eb;"
                                                           "display:grid;place-items:center;height:100vh;margin:0'><p>%1</p>").arg(text.toHtmlEscaped()).toUtf8();
                    s->write(QByteArray("HTTP/1.1 ") + status + "\r\nContent-Type: text/html; charset=utf-8\r\nConnection: close\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body);
                    s->disconnectFromHost();
                };
                if (url.path() != QStringLiteral("/callback")) { answer("404 Not Found", tr("Nothing here.")); return; }
                const QUrlQuery q(url);
                // an answer that is not for this sign-in is ignored
                if (q.queryItemValue(QStringLiteral("state"), QUrl::FullyDecoded) != m_state) { answer("400 Bad Request", tr("This page is out of date.")); return; }
                const QString code = q.queryItemValue(QStringLiteral("code"), QUrl::FullyDecoded);
                if (code.isEmpty()) {
                    answer("200 OK", tr("Sign-in cancelled. You can close this page."));
                    finishSignIn(false, tr("Sign-in was cancelled."));
                    return;
                }
                answer("200 OK", tr("You are connected. You can close this page and go back to Halfstar Studio."));
                QUrlQuery form;
                form.addQueryItem(QStringLiteral("grant_type"), QStringLiteral("authorization_code"));
                form.addQueryItem(QStringLiteral("code"), QString::fromLatin1(QUrl::toPercentEncoding(code)));
                form.addQueryItem(QStringLiteral("redirect_uri"), QString::fromLatin1(QUrl::toPercentEncoding(m_redirect)));
                form.addQueryItem(QStringLiteral("code_verifier"), m_verifier);
                m_state.clear();
                exchange(form, [this](bool ok, const QString& error) { finishSignIn(ok, error); });
            });
        }
    });
    // nobody answers forever
    QTimer::singleShot(5 * 60 * 1000, m_server, [this] { finishSignIn(false, tr("Nobody signed in within five minutes.")); });

    QUrl url = m_config.authorizeUrl;
    QUrlQuery q;
    auto add = [&q](const QString& k, const QString& v) { q.addQueryItem(k, QString::fromLatin1(QUrl::toPercentEncoding(v))); };
    add(QStringLiteral("client_id"), m_config.clientId());
    add(QStringLiteral("redirect_uri"), m_redirect);
    add(QStringLiteral("response_type"), QStringLiteral("code"));
    if (!m_config.scope.isEmpty()) add(QStringLiteral("scope"), m_config.scope);
    add(QStringLiteral("code_challenge"), QString::fromLatin1(QCryptographicHash::hash(m_verifier.toLatin1(), QCryptographicHash::Sha256).toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals)));
    add(QStringLiteral("code_challenge_method"), QStringLiteral("S256"));
    add(QStringLiteral("state"), m_state);
    for (const auto& [k, v] : m_config.extra) add(k, v);
    url.setQuery(q);
    if (!QDesktopServices::openUrl(url)) finishSignIn(false, tr("Your web browser could not be opened."));
}

void OAuthAccount::finishSignIn(bool ok, const QString& error) {
    if (m_server) { m_server->close(); m_server->deleteLater(); m_server = nullptr; }
    if (Done done = std::exchange(m_signIn, nullptr)) done(ok, error);
}

void OAuthAccount::cancelSignIn() { finishSignIn(false, {}); }

void OAuthAccount::exchange(const QUrlQuery& given, Done done) {
    QUrlQuery form = given;
    form.addQueryItem(QStringLiteral("client_id"), QString::fromLatin1(QUrl::toPercentEncoding(m_config.clientId())));
    if (const QString s = m_config.clientSecret(); !s.isEmpty()) form.addQueryItem(QStringLiteral("client_secret"), QString::fromLatin1(QUrl::toPercentEncoding(s)));
    QNetworkRequest r(m_config.tokenUrl);
    r.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/x-www-form-urlencoded"));
    r.setRawHeader("Accept", "application/json; charset=utf-8");
    r.setTransferTimeout(30000);
    QNetworkReply* reply = m_network->post(r, form.toString(QUrl::FullyEncoded).toLatin1());
    connect(reply, &QNetworkReply::finished, this, [this, reply, done, session = m_session] {
        reply->deleteLater();
        if (session != m_session) { done(false, tr("You signed out.")); return; }
        const QByteArray body = reply->readAll();
        const QJsonObject o = QJsonDocument::fromJson(body).object();
        const QString token = o["access_token"].toString();
        if (reply->error() != QNetworkReply::NoError || token.isEmpty()) {
            // refused: the permission was withdrawn, ask to sign in again
            const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            if (o["error"].toString() == QStringLiteral("invalid_grant") || status == 401) { setSecret("refresh", {}); m_token.clear(); }
            done(false, errorOf(reply, body));
            return;
        }
        m_token = token;
        m_expires = QDateTime::currentDateTimeUtc().addSecs(std::max(0, o["expires_in"].toInt(3600) - 45));
        if (const QString refresh = o["refresh_token"].toString(); !refresh.isEmpty()) setSecret("refresh", refresh);
        done(true, {});
    });
}

void OAuthAccount::withToken(QNetworkRequest request, std::function<void(QNetworkRequest)> use, Done failed) {
    auto go = [this, request, use]() mutable {
        request.setRawHeader("Authorization", m_config.headerPrefix + m_token.toLatin1());
        use(request);
    };
    if (!m_token.isEmpty() && QDateTime::currentDateTimeUtc() < m_expires) { go(); return; }
    const QString refresh = secret("refresh");
    if (refresh.isEmpty()) { failed(false, tr("Connect your account first.")); return; }
    m_waiting.push_back([go, failed](bool ok, const QString& error) mutable { if (ok) go(); else failed(false, error); });
    if (m_waiting.size() > 1) return;
    QUrlQuery form;
    form.addQueryItem(QStringLiteral("grant_type"), QStringLiteral("refresh_token"));
    form.addQueryItem(QStringLiteral("refresh_token"), QString::fromLatin1(QUrl::toPercentEncoding(refresh)));
    exchange(form, [this](bool ok, const QString& error) {
        for (const Done& done : std::exchange(m_waiting, {})) done(ok, error);
    });
}

void OAuthAccount::signOut() {
    ++m_session;
    if (const QString refresh = secret("refresh"); !refresh.isEmpty() && m_config.revokeUrl.isValid()) {
        QNetworkRequest r(m_config.revokeUrl);
        r.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/x-www-form-urlencoded"));
        QNetworkReply* reply = m_network->post(r, "token=" + QUrl::toPercentEncoding(refresh));
        connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    }
    setSecret("refresh", {});
    setSecret("account", {});
    m_token.clear();
}

QString OAuthAccount::errorOf(QNetworkReply* reply, const QByteArray& body) {
    const QJsonObject o = QJsonDocument::fromJson(body).object();
    for (const QString& s : { o["error_description"].toString(), o["error"].toObject()["message"].toString(), o["message"].toString(), o["error"].toString() })
        if (!s.isEmpty()) return s;
    return reply->errorString();
}

} // namespace halfstar
