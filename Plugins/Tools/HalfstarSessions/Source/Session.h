#pragma once
// One session: the computer that opens it is the server, the others are its clients.
//
// The server holds the reference version and gives the order of the changes. Everybody edits
// their own copy at once, sends what changed (core/ProjectDoc.h), and puts the changes that the
// server has not confirmed yet back on top of what it says: all copies end up the same.
#include "SecureLink.h"
#include "SessionAssets.h"
#include "core/ProjectDoc.h"

#include <QColor>
#include <QElapsedTimer>
#include <QFile>
#include <QTcpServer>
#include <QTimer>
#include <deque>
#include <functional>
#include <map>
#include <memory>

namespace halfstar::sessions {

// What the session does with the project of this computer
struct ProjectAccess {
    std::function<QJsonObject()> read;
    std::function<void(const QJsonObject&)> load;       // a new version from the others
    std::function<void(const QJsonObject& welcome)> replace;    // joining: another project takes the place of ours
    std::function<void(int first, int last)> idRange;
    std::function<bool()> busy;                         // in the middle of a gesture: the others wait
};

struct Person {
    int id = 0;             // 0 = the computer that opened the session
    QString name;
    QColor color;
    int track = -1;         // selected track
    QString place;          // "Mixer"
};

class Session : public QObject {
    Q_OBJECT
public:
    enum class State { Off, Hosting, Connecting, Joined, Reconnecting };
    Session(ProjectAccess access, const QString& assetFolder, const QString& version, QObject* parent = nullptr);
    ~Session() override;

    bool host(quint16 port, const QString& code, const QString& name, QString* error);
    void join(const QStringList& addresses, quint16 port, const QString& code, const QString& name);
    void leave();                               // or closes it for everybody, on the server

    State state() const { return m_state; }
    bool active() const { return m_state == State::Hosting || m_state == State::Joined || m_state == State::Reconnecting; }
    quint16 port() const { return m_server ? m_server->serverPort() : m_port; }
    int me() const { return m_me; }
    const std::map<int, Person>& people() const { return m_people; }
    int waitingSounds() const { return int(m_wanted.size()); }

    void projectEdited();                       // sends what changed here
    void setPresence(int track, const QString& place);
    void say(const QString& text);
    void remove(int person);                    // server only

    const doc::Doc& reference() const { return m_reference; }   // tests
    bool settled() const { return m_pending.empty() && m_queue.empty() && m_wanted.isEmpty(); }
    void cutForTest();                          // the network fails

    static constexpr int kMaxPeople = 8;

signals:
    void stateChanged();
    void peopleChanged();
    void said(const QString& name, const QColor& color, const QString& text);
    void came(const QString& name);
    void left(const QString& name);
    void soundsChanged();
    void ended(const QString& reason);          // empty: we left

private:
    struct Peer {                               // a client, seen from the server
        SecureLink* link = nullptr;
        int id = -1;                            // -1: has not proved that it knows the code
        QString name;
        QByteArray clientNonce, serverNonce, key;
        QElapsedTimer heard;
    };
    struct Outgoing { SecureLink* link; std::shared_ptr<QFile> file; QString hash, name; };
    struct Incoming { std::shared_ptr<QFile> file; QString name; qint64 size = 0; int from = -1; };
    struct Remote { doc::Changes changes; int by; int number; };

    // people and links
    void accept();
    void fromPeer(Peer* p, const QJsonObject& m, const QByteArray& data);
    void fromServer(const QJsonObject& m, const QByteArray& data);
    void connectNext();
    void lost();
    void drop(Peer* p, const QString& tell = {});
    void sendPeople();
    void broadcast(const QJsonObject& m, const QByteArray& data = {}, int except = -1);
    void stop(const QString& reason, bool byUs);
    void setState(State s);
    static QByteArray pack(const QJsonValue& v);
    static bool unpack(const QByteArray& data, QJsonDocument* out);

    // the project
    doc::Doc shown();                           // our copy, with references instead of paths
    void show(bool again = false);
    void settleNames();
    void remote(const doc::Changes& c, int by, int number);
    void drain();
    doc::Doc wanted() const;                    // the reference with our unconfirmed changes

    // sounds
    void askForSounds(int from);
    void sendSound(SecureLink* link, const QString& hash);
    void pump();
    void gotSound(const QJsonObject& m, const QByteArray& data, int from);

    ProjectAccess m_project;
    SessionAssets m_assets;
    QString m_version, m_code, m_name;
    State m_state = State::Off;
    int m_me = 0;
    std::map<int, Person> m_people;

    std::unique_ptr<QTcpServer> m_server;
    std::vector<std::unique_ptr<Peer>> m_peers;

    SecureLink* m_link = nullptr;               // to the server
    QStringList m_addresses;
    int m_address = 0, m_tries = 0;
    quint16 m_port = 0;
    QByteArray m_nonce, m_key;
    QElapsedTimer m_heard;

    doc::Doc m_reference;                       // what the server confirmed
    doc::Doc m_last;                            // our copy, when it was last compared
    doc::Doc m_target;                          // what our copy was made from
    std::deque<std::pair<int, doc::Changes>> m_pending;
    std::deque<Remote> m_queue;
    int m_number = 0;

    QHash<QString, int> m_wanted;               // hash -> person it was asked from
    QMultiHash<QString, SecureLink*> m_askers;  // sounds that others wait for, and that are not here yet
    std::deque<Outgoing> m_outgoing;
    QHash<QString, Incoming> m_incoming;
    QTimer m_beat, m_retry, m_drain;
};

} // namespace halfstar::sessions
