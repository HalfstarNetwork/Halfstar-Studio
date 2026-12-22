#include "SecureLink.h"

#include <QCryptographicHash>
#include <QJsonDocument>
#include <QMessageAuthenticationCode>
#include <QPasswordDigestor>
#include <QPointer>
#include <QRandomGenerator>
#include <QTimer>
#include <QtEndian>
#include <algorithm>

namespace halfstar::sessions {

static constexpr quint32 kMaxHello = 16 * 1024;             // before the other side has proved anything
static constexpr quint32 kMaxMessage = 128 * 1024 * 1024;
static const char kLetters[] = "ABCDEFGHJKMNPQRTUVWXY2346789";  // none that look alike

QByteArray randomBytes(int n) {
    QByteArray b(n, 0);
    for (char& c : b) c = char(QRandomGenerator::system()->generate() & 0xff);
    return b;
}

QString makeCode() {
    QString s;
    for (int i = 0; i < 12; ++i) {
        if (i && i % 4 == 0) s += QLatin1Char('-');
        s += QLatin1Char(kLetters[QRandomGenerator::system()->bounded(int(sizeof(kLetters)) - 1)]);
    }
    return s;
}

QString normalCode(const QString& typed) {
    QString s;
    for (const QChar c : typed.toUpper()) if (c.isLetterOrNumber()) s += c;
    return s;
}

static QByteArray hmac(const QByteArray& key, const QByteArray& data) { return QMessageAuthenticationCode::hash(data, key, QCryptographicHash::Sha256); }

QByteArray sessionKey(const QString& code, const QByteArray& clientNonce, const QByteArray& serverNonce) {
    return QPasswordDigestor::deriveKeyPbkdf2(QCryptographicHash::Sha256, normalCode(code).toUtf8(), "halfstar-session" + clientNonce + serverNonce, 20000, 32);
}
QByteArray proof(const QByteArray& key, const char* who) { return hmac(key, QByteArray("proof ") + who); }

bool sameBytes(const QByteArray& a, const QByteArray& b) {
    if (a.size() != b.size()) return false;
    unsigned char d = 0;
    for (qsizetype i = 0; i < a.size(); ++i) d |= static_cast<unsigned char>(a[i] ^ b[i]);
    return d == 0;
}

SecureLink::SecureLink(QTcpSocket* socket, QObject* parent) : QObject(parent), m_socket(socket) {
    socket->setParent(this);
    socket->setSocketOption(QAbstractSocket::LowDelayOption, 1);
    connect(socket, &QTcpSocket::readyRead, this, &SecureLink::read);
    connect(socket, &QTcpSocket::bytesWritten, this, [this] { emit sent(); });
    connect(socket, &QTcpSocket::disconnected, this, &SecureLink::end);
    connect(socket, &QTcpSocket::errorOccurred, this, &SecureLink::end);
}

void SecureLink::end() {
    if (m_ended) return;
    // What came just before the end still counts: it may say why
    const QPointer<SecureLink> alive(this);
    if (!m_dropped && m_socket->bytesAvailable() > 0) read();
    if (!alive || m_ended) return;
    m_ended = true;
    emit closed();
}
void SecureLink::close() { m_socket->disconnectFromHost(); }
void SecureLink::drop() { m_dropped = true; m_socket->abort(); end(); }
void SecureLink::finish(const QJsonObject& last) {
    // The other side hangs up once it has read this. Closed from here with something of theirs left
    // unread, the connection would be cut at once on Windows, and the message lost
    send(last);
    m_socket->flush();
    connect(this, &SecureLink::closed, this, &QObject::deleteLater);
    QTimer::singleShot(3000, this, &SecureLink::close);
    QTimer::singleShot(5000, this, &QObject::deleteLater);
}

void SecureLink::secure(const QByteArray& key, bool server) {
    const auto way = [&](const char* name) { return Way { hmac(key, QByteArray("cipher ") + name), hmac(key, QByteArray("mac ") + name), 0 }; };
    m_out = way(server ? "server" : "client");
    m_in = way(server ? "client" : "server");
}

QByteArray SecureLink::crypt(const QByteArray& data, const Way& w) {
    QByteArray out = data, block(12, 0);
    qToBigEndian<quint64>(w.count, block.data());
    for (qsizetype at = 0; at < out.size(); at += 32) {
        qToBigEndian<quint32>(quint32(at / 32), block.data() + 8);
        const QByteArray stream = hmac(w.cipher, block);
        const qsizetype n = std::min<qsizetype>(32, out.size() - at);
        for (qsizetype i = 0; i < n; ++i) out[at + i] = char(out[at + i] ^ stream[i]);
    }
    return out;
}

QByteArray SecureLink::sign(const QByteArray& data, const Way& w) {
    QByteArray number(8, 0);
    qToBigEndian<quint64>(w.count, number.data());
    QMessageAuthenticationCode m(QCryptographicHash::Sha256, w.mac);
    m.addData(number);
    m.addData(data);
    return m.result();
}

void SecureLink::send(const QJsonObject& head, const QByteArray& data) {
    if (m_ended) return;
    const QByteArray json = QJsonDocument(head).toJson(QJsonDocument::Compact);
    QByteArray body(4, 0);
    qToBigEndian<quint32>(quint32(json.size()), body.data());
    body += json;
    body += data;
    if (isSecure()) {
        body = crypt(body, m_out);
        body.prepend(sign(body, m_out));
        ++m_out.count;
    }
    QByteArray size(4, 0);
    qToBigEndian<quint32>(quint32(body.size()), size.data());
    m_socket->write(size + body);
}

void SecureLink::read() {
    m_buffer += m_socket->readAll();
    const QPointer<SecureLink> alive(this);
    while (alive && !m_ended && m_buffer.size() >= 4) {
        const quint32 n = qFromBigEndian<quint32>(m_buffer.constData());
        if (n < 4 || n > (isSecure() ? kMaxMessage : kMaxHello)) { drop(); return; }
        if (quint32(m_buffer.size()) - 4 < n) return;
        QByteArray body = m_buffer.mid(4, n);
        m_buffer.remove(0, 4 + qsizetype(n));
        if (!m_in.mac.isEmpty()) {
            if (body.size() < 36) { drop(); return; }
            const QByteArray mac = body.left(32);
            body.remove(0, 32);
            if (!sameBytes(mac, sign(body, m_in))) { drop(); return; }
            body = crypt(body, m_in);
            ++m_in.count;
        }
        const quint32 json = qFromBigEndian<quint32>(body.constData());
        if (json > quint32(body.size()) - 4) { drop(); return; }
        const QJsonObject head = QJsonDocument::fromJson(body.mid(4, json)).object();
        emit received(head, body.mid(4 + qsizetype(json)));
    }
}

} // namespace halfstar::sessions
