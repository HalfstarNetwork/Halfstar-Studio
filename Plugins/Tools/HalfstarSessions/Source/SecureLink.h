#pragma once
// Messages between two computers of a session, over TCP.
//
// Both sides know the code of the invitation. It is never sent: each side proves that it knows
// it (HMAC of random numbers chosen by both), and the keys made from it encrypt and sign every
// message after that. A message that was changed, repeated or taken out closes the link.
//   key       PBKDF2-SHA256(code, both random numbers)
//   message   length | HMAC-SHA256(number of the message, encrypted) | encrypted
//   encrypted xor with HMAC-SHA256(number of the message, block), other keys in each direction
#include <QJsonObject>
#include <QObject>
#include <QTcpSocket>
#include <QTimer>

namespace halfstar::sessions {

QByteArray randomBytes(int n);
QString makeCode();                             // "K7QX-M2PD-9RTA"
QString normalCode(const QString& typed);       // spaces, dashes and case do not matter
QByteArray sessionKey(const QString& code, const QByteArray& clientNonce, const QByteArray& serverNonce);
QByteArray proof(const QByteArray& key, const char* who);
bool sameBytes(const QByteArray& a, const QByteArray& b);   // takes the same time whatever differs

class SecureLink : public QObject {
    Q_OBJECT
public:
    explicit SecureLink(QTcpSocket* socket, QObject* parent = nullptr);   // takes the socket
    void secure(const QByteArray& key, bool server);        // from the next message on
    bool isSecure() const { return !m_out.mac.isEmpty(); }
    void send(const QJsonObject& head, const QByteArray& data = {});
    qint64 waiting() const { return m_socket->bytesToWrite(); }
    void close();                                           // after what is waiting is sent
    void drop();                                            // now
    void finish(const QJsonObject& last);                   // a last message, then the other side hangs up
    QTcpSocket* socket() const { return m_socket; }

signals:
    void received(const QJsonObject& head, const QByteArray& data);
    void sent();                                            // room for more
    void closed();                                          // once

private:
    struct Way { QByteArray cipher, mac; quint64 count = 0; };
    static QByteArray crypt(const QByteArray& data, const Way& w);
    static QByteArray sign(const QByteArray& data, const Way& w);
    void read();
    void end();
    QTcpSocket* m_socket;
    QByteArray m_buffer;
    Way m_in, m_out;
    bool m_ended = false, m_dropped = false;
};

} // namespace halfstar::sessions
