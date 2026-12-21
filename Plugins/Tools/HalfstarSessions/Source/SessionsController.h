#pragma once
// Between a session and the application: the project, the window and the status bar
#include "Session.h"

#include <QVariantList>

namespace halfstar::sessions {

struct Invitation {
    QStringList addresses;      // tried in turn: the same computer on different networks
    quint16 port = 0;
    QString code;
    QString text() const;       // "halfstar:192.168.1.20:28470/K7QX-M2PD-9RTA"
    static bool parse(const QString& text, Invitation* out);
};
QStringList localAddresses();

class SessionsController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString state READ state NOTIFY changed)             // "off", "hosting", "connecting", "joined", "reconnecting"
    Q_PROPERTY(QString invitation READ invitation NOTIFY changed)
    Q_PROPERTY(int port READ port NOTIFY changed)
    Q_PROPERTY(QVariantList people READ people NOTIFY peopleChanged)
    Q_PROPERTY(QVariantList messages READ messages NOTIFY messagesChanged)
    Q_PROPERTY(int waitingSounds READ waitingSounds NOTIFY soundsChanged)
    Q_PROPERTY(QString problem READ problem NOTIFY changed)
    Q_PROPERTY(QString myName READ myName WRITE setMyName NOTIFY changed)
public:
    explicit SessionsController(QObject* parent = nullptr);
    ~SessionsController() override;

    QString state() const;
    QString invitation() const;
    int port() const { return m_session->port(); }
    QVariantList people() const;
    QVariantList messages() const { return m_messages; }
    int waitingSounds() const { return m_session->waitingSounds(); }
    QString problem() const { return m_problem; }
    QString myName() const;
    void setMyName(const QString& n);
    QList<QColor> marks(int track) const;       // who else is on this track

    Q_INVOKABLE void start();
    Q_INVOKABLE void join(const QString& invitation);
    Q_INVOKABLE void leave();
    Q_INVOKABLE void copyInvitation();
    Q_INVOKABLE void say(const QString& text) { m_session->say(text); }
    Q_INVOKABLE void remove(int person) { m_session->remove(person); }

signals:
    void changed();
    void peopleChanged();
    void messagesChanged();
    void soundsChanged();
    void openRequested();

private:
    void add(const QString& who, const QColor& color, const QString& text);
    void presence();
    Session* m_session;
    QString m_code, m_problem;
    QVariantList m_messages;
    QTimer m_check;
    bool m_edited = false, m_replacing = false;
};

} // namespace halfstar::sessions
