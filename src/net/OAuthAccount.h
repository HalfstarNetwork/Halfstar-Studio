#pragma once
// An online account connected with OAuth 2 (authorization code with PKCE). The user signs in
// in their own browser, the answer comes back to a small server on 127.0.0.1: Halfstar Studio
// never sees the password. Used by the sharing plugins and by the Halfstar account.
#include <QDateTime>
#include <QObject>
#include <QUrl>
#include <QUrlQuery>
#include <functional>
#include <vector>

class QNetworkAccessManager;
class QNetworkReply;
class QNetworkRequest;
class QTcpServer;

namespace halfstar {

class OAuthAccount : public QObject {
    Q_OBJECT
public:
    struct Config {
        QString id;                      // where the tokens are kept
        QUrl authorizeUrl, tokenUrl, revokeUrl;
        QString scope;
        QList<QPair<QString, QString>> extra;   // more parameters for the sign-in page
        quint16 port = 0;                // fixed when the service wants an exact address, 0 = any
        QByteArray headerPrefix = "Bearer ";
        std::function<QString()> clientId, clientSecret;
    };
    using Done = std::function<void(bool ok, const QString& error)>;

    explicit OAuthAccount(Config config, QObject* parent = nullptr);
    ~OAuthAccount() override;

    bool connected() const;
    void signIn(Done done);
    void cancelSignIn();                 // the user closed the page, or changed their mind
    void signOut();
    // Gives a valid access token (renewed when needed), then calls `use` with the request signed.
    // Services change the refresh token each time it is used: calls made meanwhile wait for the same renewal
    void withToken(QNetworkRequest request, std::function<void(QNetworkRequest)> use, Done failed);
    void dropToken() { m_token.clear(); }    // the service refused it: the next call renews it
    QNetworkAccessManager& network() { return *m_network; }

    QString account() const;             // name shown next to "Connected"
    void setAccount(const QString& name);
    // Readable message of a failed reply
    static QString errorOf(QNetworkReply* reply, const QByteArray& body);

private:
    void exchange(const QUrlQuery& form, Done done);
    void finishSignIn(bool ok, const QString& error);
    QString secret(const char* name) const;
    void setSecret(const char* name, const QString& value) const;
    Config m_config;
    QNetworkAccessManager* m_network;
    QTcpServer* m_server = nullptr;
    QString m_verifier, m_state, m_redirect;
    Done m_signIn;
    std::vector<Done> m_waiting;         // for the token that is being renewed
    int m_session = 0;                   // an answer that comes after signing out is ignored
    QString m_token;
    QDateTime m_expires;
};

} // namespace halfstar
