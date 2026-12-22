#include "HalfstarAccount.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPainter>
#include <QSettings>
#include <QStandardPaths>

namespace halfstar {

static QUrl at(const QUrl& site, const char* path) { QUrl u = site; u.setPath(QLatin1String(path)); return u; }

HalfstarAccount::HalfstarAccount(QObject* parent, const QUrl& site, const QString& id)
    : QObject(parent), m_site(site), m_id(id),
      m_account({ id, at(site, "/oauth/authorize"), at(site, "/api/oauth/token"), at(site, "/api/oauth/revoke"), QStringLiteral("profile"), {}, 0, "Bearer ",
                  [] { return QStringLiteral("halfstar-studio"); }, [] { return QString(); } }) {   // no secret: PKCE protects the exchange
    m_connected = m_account.connected();
    if (!m_connected) return;
    m_name = kept("name").toString();
    m_picture = kept("picture").toString();
    if (!QFile::exists(m_picture)) m_picture.clear();
}

void HalfstarAccount::keep(const char* what, const QVariant& value) const { QSettings().setValue(QStringLiteral("account/%1/%2").arg(m_id, QLatin1String(what)), value); }
QVariant HalfstarAccount::kept(const char* what) const { return QSettings().value(QStringLiteral("account/%1/%2").arg(m_id, QLatin1String(what))); }
QString HalfstarAccount::folder() const { return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + QStringLiteral("/account/") + m_id; }

bool HalfstarAccount::isOurs(const QUrl& url) const {
    return url.isValid() && url.scheme() == m_site.scheme() && url.host() == m_site.host() && url.port() == m_site.port() && url.userInfo().isEmpty();
}

QString HalfstarAccount::initial() const {
    const auto letters = m_name.trimmed().toUcs4();
    if (letters.isEmpty()) return {};
    const char32_t first = letters.front();
    return QString::fromUcs4(&first, 1).toUpper();
}

QUrl HalfstarAccount::picture() const { return m_picture.isEmpty() ? QUrl() : QUrl::fromLocalFile(m_picture); }

void HalfstarAccount::signIn() {
    if (m_signingIn) return;
    m_signingIn = true;
    m_error.clear();
    emit changed();
    m_account.signIn([this](bool ok, const QString& error) {
        m_signingIn = false;
        m_error = ok ? QString() : error;
        if (ok) {
            forget();                       // it may be another account
            m_connected = true;
            refresh();
        }
        emit changed();
    });
}

void HalfstarAccount::cancel() { if (m_signingIn) m_account.cancelSignIn(); }

void HalfstarAccount::signOut() {
    m_account.signOut();
    m_error.clear();
    forget();
    emit changed();
}

void HalfstarAccount::forget() {
    ++m_visit;
    m_connected = false;
    m_name.clear();
    m_picture.clear();
    QSettings().remove(QStringLiteral("account/") + m_id);
    QDir(folder()).removeRecursively();
}

void HalfstarAccount::openProfile() const {
    const QUrl url(kept("page").toString());
    QDesktopServices::openUrl(isOurs(url) ? url : m_site);
}

void HalfstarAccount::refresh(bool now) {
    if (!m_connected) return;
    if (const QDateTime last = kept("read").toDateTime(); !now && last.isValid() && last <= QDateTime::currentDateTimeUtc() && last.secsTo(QDateTime::currentDateTimeUtc()) < 24 * 3600) return;
    QNetworkRequest request(at(m_site, "/api/app/v1/me"));
    request.setRawHeader("Accept", "application/json");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::SameOriginRedirectPolicy);
    request.setTransferTimeout(30000);
    // Without internet, the name and the picture stay as they were. When the user took the access back
    // on the site, the account leaves Halfstar Studio too
    const auto lost = [this, visit = m_visit] {
        if (visit != m_visit || m_account.connected()) return;
        forget();
        m_error = tr("Halfstar Studio is no longer linked to your account. Sign in again to link it.");
        emit changed();
    };
    m_account.withToken(request, [this, lost, visit = m_visit](QNetworkRequest r) {
        QNetworkReply* reply = m_account.network().get(r);
        connect(reply, &QNetworkReply::finished, this, [this, reply, lost, visit] {
            reply->deleteLater();
            if (visit != m_visit) return;
            if (reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 401) { m_account.dropToken(); return; }     // known at the next start
            const QJsonObject me = QJsonDocument::fromJson(reply->readAll()).object()["data"].toObject();
            const QString name = me["name"].toString().simplified().left(60);
            if (reply->error() != QNetworkReply::NoError || name.isEmpty()) return;
            m_name = name;
            keep("name", name);
            keep("page", me["profile_url"].toString());
            keep("read", QDateTime::currentDateTimeUtc());
            readPicture(QUrl(me["avatar_url"].toString()));
            emit changed();
        });
    }, [lost](bool, const QString&) { lost(); });
}

void HalfstarAccount::readPicture(const QUrl& url) {
    if (url.isEmpty()) {                    // it was removed
        m_picture.clear();
        keep("picture", QString());
        return;
    }
    if (!isOurs(url)) return;
    // The address changes with the picture
    const QString path = folder() + QLatin1Char('/') + QString::fromLatin1(QCryptographicHash::hash(url.toEncoded(), QCryptographicHash::Sha1).toHex().left(16)) + QStringLiteral(".png");
    if (path == m_picture && QFile::exists(path)) return;
    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::SameOriginRedirectPolicy);
    request.setTransferTimeout(30000);
    QNetworkReply* reply = m_account.network().get(request);
    connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 got, qint64) { if (got > 4 << 20) reply->abort(); });
    connect(reply, &QNetworkReply::finished, this, [this, reply, path, visit = m_visit] {
        reply->deleteLater();
        if (visit != m_visit || reply->error() != QNetworkReply::NoError) return;
        const QImage image = QImage::fromData(reply->readAll());
        if (image.isNull()) return;         // a format this computer does not read: the initial is shown
        constexpr int SIZE = 256;
        const int side = std::min(image.width(), image.height());
        const QImage square = image.copy((image.width() - side) / 2, (image.height() - side) / 2, side, side).scaled(SIZE, SIZE, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        QImage round(SIZE, SIZE, QImage::Format_ARGB32_Premultiplied);
        round.fill(Qt::transparent);
        QPainter p(&round);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(QBrush(square));
        p.drawEllipse(QRectF(0, 0, SIZE, SIZE));
        p.end();
        QDir().mkpath(folder());
        if (!round.save(path)) return;
        if (!m_picture.isEmpty() && m_picture != path) QFile::remove(m_picture);
        m_picture = path;
        keep("picture", path);
        emit changed();
    });
}

} // namespace halfstar
