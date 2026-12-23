#include "Session.h"

#include <QRegularExpression>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QtEndian>

namespace halfstar::sessions {

static constexpr int kProtocol = 1;
static constexpr int kIdsPerPerson = 10'000'000;
static constexpr qint64 kChunk = 64 * 1024, kMaxSound = 512ll * 1024 * 1024, kMaxQueued = 512 * 1024;

static QString cleanName(QString s, int max = 32) {
    s.remove(QLatin1Char('<')).remove(QLatin1Char('>'));
    return s.simplified().left(max);
}
static QColor colorOf(int id) {
    static const char* c[] = { "#0a84ff", "#ff9f0a", "#30d158", "#ff375f", "#bf5af2", "#64d2ff", "#ffd60a", "#ac8e68" };
    return QColor(QLatin1String(c[size_t(id) % 8]));
}

// ---------------------------------------------------------------------------
// Paths <-> references
// ---------------------------------------------------------------------------
static bool isSound(const QString& key) {
    static const QRegularExpression ofTrack(QStringLiteral("^t/[^/]+/(sample|pad\\d+)$"));     // samplers, drum pads
    return ofTrack.match(key).hasMatch() || (key.startsWith(QLatin1String("c/")) && key.endsWith(QLatin1String("/audio")));
}
static bool isPlugin(const QString& key) { return key.startsWith(QLatin1String("t/")) && key.endsWith(QLatin1String("/plugin")); }
static bool isEffect(const QString& key) { return key.contains(QLatin1String("/fx/")); }
// The sound that a line of the project names, "" when it names none
static QString soundOf(const QString& key, const QJsonValue& value) { return isSound(key) ? value.toString() : isEffect(key) ? value.toObject()["file"].toString() : QString(); }

static doc::Doc outside(const doc::Doc& d, SessionAssets& assets) {
    doc::Doc out = d;
    for (auto it = out.begin(); it != out.end();) {
        const QString& k = it.key();
        if (isSound(k)) it.value() = assets.soundRef(it.value().toString());
        else if (isPlugin(k)) it.value() = assets.pluginRef(it.value().toString());
        else if (isEffect(k)) {
            QJsonObject o = it.value().toObject();
            if (o.contains(QStringLiteral("plugin"))) o["plugin"] = assets.pluginRef(o["plugin"].toString());
            if (o.contains(QStringLiteral("file"))) o["file"] = assets.soundRef(o["file"].toString());
            if (o.contains(QStringLiteral("native"))) o.remove(QStringLiteral("type"));     // a number that only means something here
            it.value() = o;
        } else if (k.endsWith(QLatin1String("/instrument")) && d.contains(k.chopped(10) + QStringLiteral("native"))) { it = out.erase(it); continue; }
        ++it;
    }
    return out;
}

static doc::Doc inside(const doc::Doc& d, SessionAssets& assets) {
    doc::Doc out = d;
    for (auto it = out.begin(); it != out.end(); ++it) {
        const QString& k = it.key();
        if (isSound(k)) it.value() = assets.soundPath(it.value().toString());
        else if (isPlugin(k)) it.value() = assets.pluginPath(it.value().toString());
        else if (isEffect(k)) {
            QJsonObject o = it.value().toObject();
            if (o.contains(QStringLiteral("plugin"))) o["plugin"] = assets.pluginPath(o["plugin"].toString());
            if (o.contains(QStringLiteral("file"))) o["file"] = assets.soundPath(o["file"].toString());
            it.value() = o;
        } else if (k.endsWith(QLatin1String("/name")) || k == QLatin1String("s/title")) it.value() = cleanName(it.value().toString(), 200);
    }
    return out;
}

// ---------------------------------------------------------------------------
Session::Session(ProjectAccess access, const QString& assetFolder, const QString& version, QObject* parent)
    : QObject(parent), m_project(std::move(access)), m_assets(assetFolder), m_version(version) {
    m_beat.setInterval(5000);
    connect(&m_beat, &QTimer::timeout, this, [this] {
        const QJsonObject beat { { "is", "beat" } };
        for (size_t i = m_peers.size(); i-- > 0;) {
            Peer* p = m_peers[i].get();
            if (p->heard.elapsed() > (p->id < 0 ? 10000 : 25000)) { drop(p); continue; }
            if (p->id > 0) p->link->send(beat);
        }
        if (m_link && m_state == State::Joined) {
            if (m_heard.elapsed() > 25000) { lost(); return; }
            m_link->send(beat);
        }
    });
    m_retry.setSingleShot(true);
    connect(&m_retry, &QTimer::timeout, this, &Session::connectNext);
    m_drain.setInterval(40);
    connect(&m_drain, &QTimer::timeout, this, &Session::drain);
}

Session::~Session() {
    for (auto& p : m_peers) { p->link->disconnect(this); delete p->link; }
    if (m_link) { m_link->disconnect(this); delete m_link; }
}

void Session::setState(State s) {
    if (m_state == s) return;
    m_state = s;
    emit stateChanged();
}

QByteArray Session::pack(const QJsonValue& v) { return qCompress((v.isArray() ? QJsonDocument(v.toArray()) : QJsonDocument(v.toObject())).toJson(QJsonDocument::Compact), 5); }
bool Session::unpack(const QByteArray& data, QJsonDocument* out) {
    if (data.size() < 5 || qFromBigEndian<quint32>(data.constData()) > 256u * 1024 * 1024) return false;    // size once unpacked
    *out = QJsonDocument::fromJson(qUncompress(data));
    return !out->isNull();
}

// ---------------------------------------------------------------------------
// Server
// ---------------------------------------------------------------------------
bool Session::host(quint16 port, const QString& code, const QString& name, QString* error) {
    if (m_state != State::Off) leave();
    m_server = std::make_unique<QTcpServer>();
    if (!m_server->listen(QHostAddress::Any, port)) {
        if (error) *error = QStringLiteral("The port %1 cannot be opened: %2").arg(port).arg(m_server->errorString());
        m_server.reset();
        return false;
    }
    connect(m_server.get(), &QTcpServer::newConnection, this, &Session::accept);
    m_code = code;
    m_name = cleanName(name);
    m_me = 0;
    m_people = { { 0, { 0, m_name, colorOf(0), -1, {} } } };
    m_project.idRange(1, kIdsPerPerson - 1);
    m_last = shown();
    m_reference = m_target = m_last;
    m_beat.start();
    setState(State::Hosting);
    emit peopleChanged();
    return true;
}

void Session::accept() {
    while (QTcpSocket* s = m_server ? m_server->nextPendingConnection() : nullptr) {
        if (m_peers.size() >= kMaxPeople * 3) { s->abort(); s->deleteLater(); continue; }
        auto peer = std::make_unique<Peer>();
        Peer* p = peer.get();
        p->link = new SecureLink(s, this);
        p->heard.start();
        connect(p->link, &SecureLink::received, this, [this, p](const QJsonObject& m, const QByteArray& d) { fromPeer(p, m, d); });
        connect(p->link, &SecureLink::closed, this, [this, p] { drop(p); });
        connect(p->link, &SecureLink::sent, this, &Session::pump);
        m_peers.push_back(std::move(peer));
    }
}

void Session::drop(Peer* p, const QString& tell) {
    const auto it = std::find_if(m_peers.begin(), m_peers.end(), [p](const auto& q) { return q.get() == p; });
    if (it == m_peers.end()) return;
    const std::unique_ptr<Peer> gone = std::move(*it);
    m_peers.erase(it);
    SecureLink* link = gone->link;
    link->disconnect(this);
    std::erase_if(m_outgoing, [link](const Outgoing& o) { return o.link == link; });
    for (auto a = m_askers.begin(); a != m_askers.end();) a = a.value() == link ? m_askers.erase(a) : std::next(a);
    if (!tell.isEmpty()) { link->finish({ { "is", "bye" }, { "why", tell } }); }
    else { link->drop(); link->deleteLater(); }
    if (gone->id <= 0) return;
    // sounds that were asked from this person: from anybody else who has them
    const QStringList asked = m_wanted.keys(gone->id);
    for (const QString& h : asked) { m_wanted.remove(h); m_incoming.remove(h); }
    m_people.erase(gone->id);
    emit left(gone->name);
    sendPeople();
    if (!asked.isEmpty()) askForSounds(-1);
}

void Session::broadcast(const QJsonObject& m, const QByteArray& data, int except) {
    for (auto& p : m_peers) if (p->id > 0 && p->id != except) p->link->send(m, data);
}

void Session::sendPeople() {
    QJsonArray a;
    for (const auto& [id, p] : m_people) a.append(QJsonObject { { "id", id }, { "name", p.name }, { "track", p.track }, { "place", p.place } });
    broadcast({ { "is", "people" }, { "people", a } });
    emit peopleChanged();
}

void Session::fromPeer(Peer* p, const QJsonObject& m, const QByteArray& data) {
    p->heard.restart();
    const QString is = m["is"].toString();
    if (p->id < 0) {
        // --- Handshake ---
        if (is == QLatin1String("hello") && p->serverNonce.isEmpty()) {
            p->clientNonce = QByteArray::fromHex(m["nonce"].toString().toLatin1());
            p->name = cleanName(m["name"].toString());
            if (p->name.isEmpty()) p->name = QStringLiteral("Guest");
            if (m["protocol"].toInt() != kProtocol || m["version"].toString() != m_version) {
                drop(p, QStringLiteral("This session uses Halfstar Studio %1, and you have %2. Use the same version.").arg(m_version, cleanName(m["version"].toString())));
                return;
            }
            if (p->clientNonce.size() != 32) { drop(p); return; }
            p->serverNonce = randomBytes(32);
            p->key = sessionKey(m_code, p->clientNonce, p->serverNonce);
            p->link->send({ { "is", "challenge" }, { "nonce", QString::fromLatin1(p->serverNonce.toHex()) } });
            return;
        }
        if (is == QLatin1String("proof") && !p->key.isEmpty()) {
            if (!sameBytes(QByteArray::fromHex(m["proof"].toString().toLatin1()), proof(p->key, "client"))) { drop(p, QStringLiteral("The code of the invitation is not the right one.")); return; }
            int id = m["was"].toInt();      // coming back after a network failure: the same number, if it is free
            if (id <= 0 || id >= kMaxPeople || m_people.count(id)) for (id = 1; m_people.count(id); ++id) {}
            if (id >= kMaxPeople) { drop(p, QStringLiteral("This session is full.")); return; }
            projectEdited();
            p->id = id;
            p->link->send({ { "is", "proof" }, { "proof", QString::fromLatin1(proof(p->key, "server").toHex()) } });
            p->link->secure(p->key, true);
            const QJsonObject here = m_project.read();
            p->link->send({ { "is", "welcome" }, { "you", id }, { "loopStart", here["loopStart"] }, { "loopEnd", here["loopEnd"] } }, pack(doc::toJson(m_reference)));
            m_people[id] = { id, p->name, colorOf(id), -1, {} };
            emit came(p->name);
            sendPeople();
            return;
        }
        drop(p);
        return;
    }

    if (is == QLatin1String("edit")) {
        QJsonDocument d;
        if (!unpack(data, &d)) { drop(p); return; }
        doc::Changes c = doc::changesFromJson(d.array());
        // a sound or a plugin is always a reference, never a path
        for (auto it = c.begin(); it != c.end(); ++it) {
            QString hash, name;
            if (isSound(it.key()) && !it.value().isUndefined() && !SessionAssets::parse(it.value().toString(), &hash, &name)) it.value() = QString();
            else if (isEffect(it.key()) && it.value().toObject().contains("file") && !SessionAssets::parse(soundOf(it.key(), it.value()), &hash, &name)) { QJsonObject o = it.value().toObject(); o.remove("file"); it.value() = o; }
        }
        remote(c, p->id, m["n"].toInt());
    } else if (is == QLatin1String("here")) {
        Person& who = m_people[p->id];
        who.track = m["track"].toInt(-1);
        who.place = cleanName(m["place"].toString());
        sendPeople();
    } else if (is == QLatin1String("say")) {
        const QString text = m["text"].toString().left(500);
        broadcast({ { "is", "say" }, { "by", p->id }, { "text", text } }, {}, p->id);
        emit said(p->name, colorOf(p->id), text);
    } else if (is == QLatin1String("want")) {
        sendSound(p->link, m["hash"].toString());
    } else if (is == QLatin1String("sound")) {
        gotSound(m, data, p->id);
    } else if (is == QLatin1String("bye")) {
        drop(p);
    }
}

void Session::remove(int person) {
    for (auto& p : m_peers) if (p->id == person && person > 0) { drop(p.get(), QStringLiteral("You were removed from the session.")); return; }
}

// ---------------------------------------------------------------------------
// Client
// ---------------------------------------------------------------------------
void Session::join(const QStringList& addresses, quint16 port, const QString& code, const QString& name) {
    if (m_state != State::Off) leave();
    m_addresses = addresses;
    m_address = 0;
    m_tries = 0;
    m_port = port;
    m_code = code;
    m_name = cleanName(name);
    m_me = 0;
    m_beat.start();
    setState(State::Connecting);
    connectNext();
}

void Session::connectNext() {
    if (m_state != State::Connecting && m_state != State::Reconnecting) return;
    if (m_link) { m_link->disconnect(this); m_link->drop(); m_link->deleteLater(); m_link = nullptr; }
    if (m_address >= m_addresses.size()) {
        m_address = 0;
        if (m_state == State::Connecting || ++m_tries > 40) {
            stop(m_state == State::Connecting ? QStringLiteral("Nobody answers at this address. Check that the session is open, that both computers are on the same network, or that the port %1 is forwarded.").arg(m_port)
                                              : QStringLiteral("The connection is lost. Your copy of the project is still here."), false);
            return;
        }
        m_retry.start(3000);
        return;
    }
    auto* s = new QTcpSocket;
    m_link = new SecureLink(s, this);
    m_key.clear();
    m_nonce = randomBytes(32);
    const QString address = m_addresses[m_address++];
    connect(m_link, &SecureLink::received, this, &Session::fromServer);
    connect(m_link, &SecureLink::sent, this, &Session::pump);
    connect(m_link, &SecureLink::closed, this, [this, link = m_link] { QTimer::singleShot(0, this, [this, link] { if (link == m_link) lost(); }); });
    connect(s, &QTcpSocket::connected, this, [this] {
        m_heard.start();
        m_link->send({ { "is", "hello" }, { "protocol", kProtocol }, { "version", m_version }, { "name", m_name }, { "nonce", QString::fromLatin1(m_nonce.toHex()) } });
    });
    // an address that does not answer (another network of the server) must not hold the next one
    QTimer::singleShot(8000, m_link, [this, link = m_link] { if (link == m_link && m_state != State::Joined) link->drop(); });
    s->connectToHost(address, m_port);
}

void Session::lost() {
    if (!m_link) return;
    m_link->disconnect(this);
    m_link->drop();
    m_link->deleteLater();
    m_link = nullptr;
    m_outgoing.clear();
    m_incoming.clear();
    m_wanted.clear();
    if (m_state == State::Joined) {
        // Work goes on: what is done in the meantime is sent when the server answers again
        m_people = { { m_me, m_people[m_me] } };
        m_address = 0;
        m_tries = 0;
        setState(State::Reconnecting);
        emit peopleChanged();
        m_retry.start(500);
    } else if (m_state == State::Connecting || m_state == State::Reconnecting) {
        connectNext();
    }
}

void Session::fromServer(const QJsonObject& m, const QByteArray& data) {
    m_heard.restart();
    const QString is = m["is"].toString();
    if (is == QLatin1String("bye")) { stop(cleanName(m["why"].toString(), 200), false); return; }
    if (is == QLatin1String("challenge") && m_key.isEmpty()) {
        const QByteArray nonce = QByteArray::fromHex(m["nonce"].toString().toLatin1());
        if (nonce.size() != 32) { m_link->drop(); return; }
        m_key = sessionKey(m_code, m_nonce, nonce);
        m_link->send({ { "is", "proof" }, { "proof", QString::fromLatin1(proof(m_key, "client").toHex()) }, { "was", m_me } });
        return;
    }
    if (is == QLatin1String("proof") && !m_key.isEmpty() && !m_link->isSecure()) {
        if (!sameBytes(QByteArray::fromHex(m["proof"].toString().toLatin1()), proof(m_key, "server"))) { stop(QStringLiteral("The computer that answers does not know the code of the invitation."), false); return; }
        m_link->secure(m_key, false);
        return;
    }
    if (!m_link->isSecure()) return;

    if (is == QLatin1String("welcome")) {
        QJsonDocument d;
        if (!unpack(data, &d)) { m_link->drop(); return; }
        const bool again = m_state == State::Reconnecting;
        if (again) projectEdited();                     // what was done since the last comparison
        m_me = m["you"].toInt();
        m_reference.clear();
        doc::apply(m_reference, doc::changesFromJson(d.array()));
        m_queue.clear();
        if (!again) {
            m_pending.clear();
            m_number = 0;
            m_project.replace(m);
        }
        m_project.idRange(m_me * kIdsPerPerson, (m_me + 1) * kIdsPerPerson - 1);
        setState(State::Joined);
        show(true);
        m_project.idRange(m_me * kIdsPerPerson, (m_me + 1) * kIdsPerPerson - 1);
        for (const auto& [n, c] : m_pending) m_link->send({ { "is", "edit" }, { "n", n } }, pack(doc::toJson(c)));
        return;
    }
    if (m_state != State::Joined) return;
    if (is == QLatin1String("edit")) {
        QJsonDocument d;
        if (!unpack(data, &d)) { m_link->drop(); return; }
        remote(doc::changesFromJson(d.array()), m["by"].toInt(), m["n"].toInt());
    } else if (is == QLatin1String("people")) {
        std::map<int, Person> all;
        for (const auto& v : m["people"].toArray()) {
            const QJsonObject o = v.toObject();
            const int id = o["id"].toInt();
            all[id] = { id, cleanName(o["name"].toString()), colorOf(id), o["track"].toInt(-1), cleanName(o["place"].toString()) };
        }
        const auto before = std::exchange(m_people, all);
        if (before.size() > 1) {
            for (const auto& [id, p] : all) if (!before.count(id)) emit came(p.name);
            for (const auto& [id, p] : before) if (!all.count(id)) emit left(p.name);
        }
        emit peopleChanged();
    } else if (is == QLatin1String("say")) {
        const auto it = m_people.find(m["by"].toInt());
        emit said(it == m_people.end() ? QString() : it->second.name, colorOf(m["by"].toInt()), m["text"].toString().left(500));
    } else if (is == QLatin1String("want")) {
        sendSound(m_link, m["hash"].toString());
    } else if (is == QLatin1String("sound")) {
        gotSound(m, data, 0);
    }
}

// ---------------------------------------------------------------------------
// Both
// ---------------------------------------------------------------------------
void Session::leave() { stop({}, true); }

void Session::stop(const QString& reason, bool byUs) {
    if (m_state == State::Off) return;
    const bool was = active();
    m_beat.stop();
    m_retry.stop();
    m_drain.stop();
    if (m_server) {
        while (!m_peers.empty()) drop(m_peers.back().get(), QStringLiteral("The session is closed. Your copy of the project is still here."));
        m_server.reset();
    }
    if (m_link) {
        SecureLink* l = std::exchange(m_link, nullptr);
        l->disconnect(this);
        if (l->isSecure()) l->send({ { "is", "bye" } });
        l->close();
        QTimer::singleShot(3000, l, &QObject::deleteLater);
    }
    m_people.clear();
    m_pending.clear();
    m_queue.clear();
    m_wanted.clear();
    m_askers.clear();
    m_outgoing.clear();
    m_incoming.clear();
    m_reference.clear();
    m_last.clear();
    m_target.clear();
    if (was) m_project.idRange(0, 0);
    setState(State::Off);
    emit peopleChanged();
    emit soundsChanged();
    emit ended(byUs ? QString() : reason);
}

void Session::setPresence(int track, const QString& place) {
    if (!active()) return;
    Person& p = m_people[m_me];
    if (p.track == track && p.place == place) return;
    p.track = track;
    p.place = place;
    if (m_server) sendPeople();
    else if (m_link && m_state == State::Joined) m_link->send({ { "is", "here" }, { "track", track }, { "place", place } });
}

void Session::say(const QString& text) {
    const QString t = text.trimmed().left(500);
    if (t.isEmpty() || !active()) return;
    if (m_server) broadcast({ { "is", "say" }, { "by", 0 }, { "text", t } });
    else if (m_link && m_state == State::Joined) m_link->send({ { "is", "say" }, { "text", t } });
    else return;
    emit said(m_name, colorOf(m_me), t);
}

void Session::cutForTest() {
    if (m_link) m_link->drop();
    for (size_t i = m_peers.size(); i-- > 0;) drop(m_peers[i].get());
}

// ---------------------------------------------------------------------------
// The project
// ---------------------------------------------------------------------------
doc::Doc Session::shown() { return outside(doc::flatten(m_project.read()), m_assets); }

doc::Doc Session::wanted() const {
    doc::Doc d = m_reference;
    for (const auto& [n, c] : m_pending) doc::apply(d, c);
    return d;
}

void Session::projectEdited() {
    if (!active()) return;
    doc::Doc now = shown();
    const doc::Changes c = doc::diff(m_last, now);
    if (c.isEmpty()) return;
    m_last = std::move(now);
    doc::apply(m_target, c);
    if (m_server) {
        doc::apply(m_reference, c);
        broadcast({ { "is", "edit" }, { "by", 0 } }, pack(doc::toJson(c)));
    } else {
        m_pending.push_back({ ++m_number, c });
        if (m_link && m_state == State::Joined) m_link->send({ { "is", "edit" }, { "n", m_number } }, pack(doc::toJson(c)));
    }
}

void Session::remote(const doc::Changes& c, int by, int number) {
    m_queue.push_back({ c, by, number });
    drain();
}

void Session::drain() {
    if (m_queue.empty()) { m_drain.stop(); return; }
    if (m_project.busy && m_project.busy()) { m_drain.start(); return; }
    m_drain.stop();
    projectEdited();
    std::vector<int> from;
    while (!m_queue.empty()) {
        const Remote r = std::move(m_queue.front());
        m_queue.pop_front();
        doc::apply(m_reference, r.changes);
        if (m_server) broadcast({ { "is", "edit" }, { "by", r.by }, { "n", r.number } }, pack(doc::toJson(r.changes)));
        else if (r.by == m_me) while (!m_pending.empty() && m_pending.front().first <= r.number) m_pending.pop_front();
        from.push_back(r.by);
    }
    show();
    for (const int by : from) askForSounds(by);
}

void Session::show(bool again) {
    doc::Doc target = wanted();
    if (!again && target == m_target) return;           // our own changes, confirmed
    m_target = std::move(target);
    m_project.load(doc::build(inside(m_target, m_assets), m_project.read()));
    m_last = shown();
    settle();
    askForSounds(0);
}

// Two people can give the same name to a track at the same time, or each make a half of a route that
// goes round in circles, and loading the project then changes one of them. The server decides which, and
// tells the others: if each computer chose by itself, they could end up with different songs.
void Session::settle() {
    if (!m_server) return;
    const auto ours = [](const QString& key) {
        static const QStringList fields { "/name", "/output", "/sends", "/notesFrom", "/outputOf", "/outputPair" };
        return key.startsWith(QLatin1String("t/")) && key.count(QLatin1Char('/')) == 2 && std::any_of(fields.begin(), fields.end(), [&](const QString& f) { return key.endsWith(f); });
    };
    doc::Changes settled = doc::diff(m_target, m_last);
    for (auto it = settled.begin(); it != settled.end();) if (ours(it.key())) ++it; else it = settled.erase(it);
    if (settled.isEmpty()) return;
    doc::apply(m_reference, settled);
    doc::apply(m_target, settled);
    broadcast({ { "is", "edit" }, { "by", 0 } }, pack(doc::toJson(settled)));
}

// ---------------------------------------------------------------------------
// Sounds
// ---------------------------------------------------------------------------
void Session::askForSounds(int from) {
    bool changed = false;
    for (auto it = m_target.begin(); it != m_target.end(); ++it) {
        const QString sound = soundOf(it.key(), it.value());
        QString hash, name;
        if (sound.isEmpty() || !SessionAssets::parse(sound, &hash, &name) || m_wanted.contains(hash)) continue;
        bool missing = false;
        m_assets.soundPath(sound, &missing);
        if (!missing) continue;
        if (!m_server) {
            if (m_link && m_state == State::Joined) { m_link->send({ { "is", "want" }, { "hash", hash } }); m_wanted[hash] = 0; changed = true; }
            continue;
        }
        // the server asks the person who added it, or anybody
        for (auto& p : m_peers)
            if (p->id > 0 && (p->id == from || from < 0)) { p->link->send({ { "is", "want" }, { "hash", hash } }); m_wanted[hash] = p->id; changed = true; break; }
    }
    if (changed) emit soundsChanged();
}

void Session::sendSound(SecureLink* link, const QString& hash) {
    const QString path = m_assets.fileOf(hash);
    auto f = std::make_shared<QFile>(path);
    if (path.isEmpty() || !f->open(QIODevice::ReadOnly) || f->size() > kMaxSound) {
        if (m_server && hash.size() == 64) { if (!m_askers.contains(hash, link)) m_askers.insert(hash, link); }  // as soon as it is here
        else link->send({ { "is", "sound" }, { "hash", hash }, { "size", -1 } });
        return;
    }
    for (const auto& o : m_outgoing) if (o.link == link && o.hash == hash) return;
    m_outgoing.push_back({ link, f, hash, QFileInfo(path).fileName() });
    pump();
}

// A piece at a time, so that edits do not wait behind a long file
void Session::pump() {
    for (size_t i = 0; i < m_outgoing.size();) {
        Outgoing& o = m_outgoing[i];
        bool done = false;
        while (!done && o.link->waiting() < kMaxQueued) {
            const qint64 at = o.file->pos();
            const QByteArray piece = o.file->read(kChunk);
            o.link->send({ { "is", "sound" }, { "hash", o.hash }, { "name", o.name }, { "size", o.file->size() }, { "at", at } }, piece);
            done = o.file->atEnd() || piece.isEmpty();
        }
        if (done) m_outgoing.erase(m_outgoing.begin() + std::ptrdiff_t(i));
        else ++i;
    }
}

void Session::gotSound(const QJsonObject& m, const QByteArray& data, int from) {
    const QString hash = m["hash"].toString();
    const auto asked = m_wanted.constFind(hash);
    if (asked == m_wanted.constEnd() || *asked != from) return;         // nobody asked
    const auto fail = [&] { m_wanted.remove(hash); m_incoming.remove(hash); emit soundsChanged(); };
    const qint64 size = qint64(m["size"].toDouble()), at = qint64(m["at"].toDouble());
    if (size <= 0 || size > kMaxSound) { fail(); return; }
    // the name comes from the project: the same everywhere
    QString name;
    for (auto it = m_target.begin(); it != m_target.end() && name.isEmpty(); ++it) {
        QString h, n;
        if (SessionAssets::parse(soundOf(it.key(), it.value()), &h, &n) && h == hash) name = n;
    }
    if (name.isEmpty()) { fail(); return; }
    Incoming& in = m_incoming[hash];
    const QString place = m_assets.placeFor(hash, name);
    if (at == 0) {
        QDir().mkpath(QFileInfo(place).absolutePath());
        in = { std::make_shared<QFile>(place + QStringLiteral(".part")), name, size, from };
        if (!in.file->open(QIODevice::WriteOnly | QIODevice::Truncate)) { fail(); return; }
    }
    if (!in.file || in.file->pos() != at || at + data.size() > in.size) { fail(); return; }
    in.file->write(data);
    if (in.file->pos() < in.size) return;

    const auto file = in.file;
    file->close();
    m_wanted.remove(hash);
    m_incoming.remove(hash);
    if (SessionAssets::hashOf(file->fileName()) != hash) { file->remove(); emit soundsChanged(); return; }
    QFile::remove(place);
    file->rename(place);
    m_assets.add(hash, place);
    projectEdited();
    show(true);                     // the sound takes its place
    emit soundsChanged();
    const auto askers = m_askers.values(hash);
    m_askers.remove(hash);
    for (SecureLink* l : askers) sendSound(l, hash);
}

} // namespace halfstar::sessions
