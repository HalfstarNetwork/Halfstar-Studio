#include "SessionsController.h"
#include "core/App.h"
#include "core/PluginOptions.h"
#include "quick/Studio.h"

#include <QClipboard>
#include <QDir>
#include <QGuiApplication>
#include <QNetworkInterface>
#include <QRegularExpression>

namespace halfstar::sessions {

static const QString kPlugin = QStringLiteral("HalfstarSessions");

// ---------------------------------------------------------------------------
// Invitation
// ---------------------------------------------------------------------------
QString Invitation::text() const { return QStringLiteral("halfstar:%1:%2/%3").arg(addresses.join(QLatin1Char(','))).arg(port).arg(code); }

bool Invitation::parse(const QString& text, Invitation* out) {
    static const QRegularExpression re(QStringLiteral("(?:halfstar:)?([A-Za-z0-9.,\\-]+):(\\d{1,5})/([A-Za-z0-9\\-]{8,20})"));
    const auto m = re.match(text.simplified());
    if (!m.hasMatch()) return false;
    out->addresses = m.captured(1).split(QLatin1Char(','), Qt::SkipEmptyParts).mid(0, 8);
    out->code = m.captured(3);
    const int port = m.captured(2).toInt();
    out->port = quint16(port);
    return port > 0 && port < 65536 && !out->addresses.isEmpty();
}

QStringList localAddresses() {
    QStringList real, other;
    static const QRegularExpression made(QStringLiteral("docker|veth|virbr|vmware|virtualbox|vbox|vethernet|hyper-v|wsl"), QRegularExpression::CaseInsensitiveOption);
    for (const auto& i : QNetworkInterface::allInterfaces()) {
        if (!(i.flags() & QNetworkInterface::IsUp) || !(i.flags() & QNetworkInterface::IsRunning) || (i.flags() & QNetworkInterface::IsLoopBack)) continue;
        for (const auto& e : i.addressEntries()) {
            const QHostAddress a = e.ip();
            if (a.protocol() != QAbstractSocket::IPv4Protocol || a.isLinkLocal()) continue;
            (made.match(i.humanReadableName()).hasMatch() ? other : real) << a.toString();
        }
    }
    return (real.isEmpty() ? other : real).mid(0, 4);
}

// ---------------------------------------------------------------------------
SessionsController::SessionsController(QObject* parent) : QObject(parent) {
    auto& app = App::get();
    ProjectAccess a;
    a.read = [] { auto& p = App::get().project(); auto g = p.lock(); return p.toJson(); };
    a.load = [](const QJsonObject& o) { App::get().loadShared(o); };
    a.replace = [this](const QJsonObject& welcome) {
        m_replacing = true;
        auto& app = App::get();
        app.newProject(QStringLiteral("-"));        // an empty one: ours stays as it was saved
        { auto g = app.project().lock(); app.project().loopStart = std::max(0, welcome["loopStart"].toInt()); app.project().loopEnd = std::max(app.project().loopStart + app.project().meter.barTicks(), welcome["loopEnd"].toInt()); }
        m_replacing = false;
    };
    a.idRange = [](int first, int last) { auto& p = App::get().project(); auto g = p.lock(); p.setIdRange(first, last); };
    a.busy = [] { return QGuiApplication::mouseButtons() != Qt::NoButton; };        // somebody drags a note or a knob here
    m_session = new Session(a, App::userDir() + QStringLiteral("/Sessions"), QStringLiteral(HALFSTAR_VERSION), this);

    connect(&app, &App::historyChanged, m_session, [this] { m_edited = false; m_session->projectEdited(); });
    connect(&app, &App::projectChanged, this, [this] { m_edited = true; });
    connect(&app, &App::notesChanged, this, [this] { m_edited = true; });
    connect(&app, &App::titleChanged, this, [this] { m_edited = true; });       // saved: the settings of VST3 plugins
    m_check.setInterval(1000);                                                    // edits that are not in the history
    connect(&m_check, &QTimer::timeout, this, [this] {
        if (!m_edited || QGuiApplication::mouseButtons() != Qt::NoButton) return;
        m_edited = false;
        m_session->projectEdited();
    });
    connect(&app, &App::projectReplaced, this, [this] {
        if (m_replacing || !m_session->active()) return;
        m_session->leave();
        m_problem = QStringLiteral("The session ended because another project was opened.");
        emit changed();
    });
    connect(&app, &App::trackSelected, this, &SessionsController::presence);
    if (Studio* s = Studio::instance()) connect(s, &Studio::currentPanelChanged, this, &SessionsController::presence);

    connect(m_session, &Session::stateChanged, this, [this] {
        if (m_session->active()) { m_problem.clear(); m_check.start(); presence(); } else m_check.stop();
        if (m_session->state() == Session::State::Joined) {
            auto& app = App::get();
            int first = 0;
            { auto g = app.project().lock(); if (!app.project().tracks.empty()) first = app.project().tracks.front().id; }
            if (app.selectedTrack() == MASTER_ID && first) app.selectTrack(first);
            if (Studio::instance()) emit Studio::instance()->projectOpened();
        }
        emit changed();
        emit peopleChanged();
        emit App::get().marksChanged();
    });
    connect(m_session, &Session::peopleChanged, this, [this] { emit peopleChanged(); emit App::get().marksChanged(); });
    connect(m_session, &Session::soundsChanged, this, &SessionsController::soundsChanged);
    connect(m_session, &Session::said, this, &SessionsController::add);
    const auto tell = [this](const QString& text) {
        add({}, {}, text);
        if (pluginOption(kPlugin, QStringLiteral("follow")).toBool()) emit App::get().statusMessage(text);
    };
    connect(m_session, &Session::came, this, [tell](const QString& n) { tell(QStringLiteral("%1 joined the session").arg(n)); });
    connect(m_session, &Session::left, this, [tell](const QString& n) { tell(QStringLiteral("%1 left the session").arg(n)); });
    connect(m_session, &Session::ended, this, [this](const QString& why) {
        m_problem = why;
        if (!why.isEmpty()) emit App::get().statusMessage(why);
        emit changed();
    });
}

SessionsController::~SessionsController() { m_session->disconnect(this); m_session->leave(); }

QString SessionsController::state() const {
    switch (m_session->state()) {
    case Session::State::Hosting: return QStringLiteral("hosting");
    case Session::State::Connecting: return QStringLiteral("connecting");
    case Session::State::Joined: return QStringLiteral("joined");
    case Session::State::Reconnecting: return QStringLiteral("reconnecting");
    case Session::State::Off: break;
    }
    return QStringLiteral("off");
}

QString SessionsController::myName() const {
    const QString n = pluginOption(kPlugin, QStringLiteral("name")).toString().trimmed();
    return n.isEmpty() ? QDir::home().dirName() : n;
}
void SessionsController::setMyName(const QString& n) {
    if (n.trimmed() == myName()) return;
    setPluginOption(kPlugin, QStringLiteral("name"), n.trimmed());
    emit changed();
}

QString SessionsController::invitation() const {
    if (m_session->state() != Session::State::Hosting) return {};
    Invitation i;
    i.addresses = localAddresses();
    if (const QString a = pluginOption(kPlugin, QStringLiteral("address")).toString().trimmed(); !a.isEmpty()) i.addresses << a;
    if (i.addresses.isEmpty()) i.addresses << QStringLiteral("127.0.0.1");
    i.port = m_session->port();
    i.code = m_code;
    return i.text();
}

QVariantList SessionsController::people() const {
    QVariantList l;
    for (const auto& [id, p] : m_session->people()) {
        QString where = p.place;
        {
            auto& pr = App::get().project();
            auto g = pr.lock();
            if (const Track* t = p.track >= 0 ? pr.track(p.track) : nullptr) where = where.isEmpty() ? t->name : t->name + QStringLiteral(" · ") + where;
        }
        l << QVariantMap { { "id", id }, { "name", p.name }, { "initial", p.name.left(1).toUpper() }, { "color", p.color }, { "where", where },
                           { "me", id == m_session->me() }, { "server", id == 0 }, { "removable", m_session->state() == Session::State::Hosting && id != 0 } };
    }
    return l;
}

QList<QColor> SessionsController::marks(int track) const {
    QList<QColor> l;
    if (m_session->active()) for (const auto& [id, p] : m_session->people()) if (id != m_session->me() && p.track == track) l << p.color;
    return l;
}

void SessionsController::start() {
    m_code = makeCode();
    m_messages.clear();
    m_problem.clear();
    QString error;
    const int port = pluginOption(kPlugin, QStringLiteral("port")).toString().toInt();
    if (!m_session->host(quint16(port > 0 && port < 65536 ? port : 28470), m_code, myName(), &error)) m_problem = error;
    emit messagesChanged();
    emit changed();
}

void SessionsController::join(const QString& text) {
    Invitation i;
    m_problem.clear();
    if (!Invitation::parse(text, &i)) m_problem = QStringLiteral("This is not an invitation. It looks like halfstar:192.168.1.20:28470/K7QX-M2PD-9RTA");
    else {
        // the project of the session takes the place of ours
        if (Studio* s = Studio::instance(); s && !s->maybeSave()) return;
        m_messages.clear();
        emit messagesChanged();
        m_session->join(i.addresses, i.port, i.code, myName());
    }
    emit changed();
}

void SessionsController::leave() { m_session->leave(); }

void SessionsController::copyInvitation() {
    QGuiApplication::clipboard()->setText(invitation());
    emit App::get().statusMessage(QStringLiteral("Invitation copied: send it to the people you work with."));
}

void SessionsController::add(const QString& who, const QColor& color, const QString& text) {
    m_messages << QVariantMap { { "who", who }, { "color", color.isValid() ? color : QColor(Qt::gray) }, { "text", text } };
    if (m_messages.size() > 200) m_messages.removeFirst();
    emit messagesChanged();
}

void SessionsController::presence() {
    m_session->setPresence(App::get().selectedTrack(), Studio::instance() ? Studio::instance()->currentPanel() : QString());
}

} // namespace halfstar::sessions
