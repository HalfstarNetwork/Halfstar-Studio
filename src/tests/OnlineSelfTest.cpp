#include "OnlineSelfTest.h"
#include "net/Archive.h"
#include "net/HalfstarAccount.h"
#include "net/OAuthAccount.h"
#include "core/PluginManager.h"
#include "net/Registry.h"
#include "net/SecretStore.h"

#include <QCryptographicHash>
#include <QDesktopServices>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QBuffer>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTimer>
#include <cstdio>

namespace halfstar {

// Plays the part of the user's web browser and of the sign-in page
class FakeBrowser : public QObject {
    Q_OBJECT
public:
    QUrl opened;
    QNetworkAccessManager net;
    bool wrongState = false, refuse = false, silent = false;
public slots:
    void open(const QUrl& url) {
        opened = url;
        if (silent) return;
        const QUrlQuery q(url);
        QUrl back(q.queryItemValue(QStringLiteral("redirect_uri"), QUrl::FullyDecoded));
        QUrlQuery answer;
        if (refuse) answer.addQueryItem(QStringLiteral("error"), QStringLiteral("access_denied"));
        else answer.addQueryItem(QStringLiteral("code"), QStringLiteral("code%2F1"));
        answer.addQueryItem(QStringLiteral("state"), wrongState ? QStringLiteral("forged") : q.queryItemValue(QStringLiteral("state")));
        back.setQuery(answer);
        QNetworkReply* r = net.get(QNetworkRequest(back));
        connect(r, &QNetworkReply::finished, r, &QObject::deleteLater);
        if (wrongState) { wrongState = false; QTimer::singleShot(200, this, [this, url] { open(url); }); }
    }
};

// Plays the part of halfstar-app.com: tokens that change each time they are used, a profile, a picture
class FakeHalfstar : public QObject {
public:
    QTcpServer server;
    QString name = QStringLiteral("Zoé <b>Beats</b>");
    QByteArray picture;
    QString pictureUrl;
    QString access, refresh;            // the only ones accepted
    int renewals = 0, reads = 0, revoked = 0;
    bool linked = false, offline = false;

    FakeHalfstar() {
        server.listen(QHostAddress::LocalHost);
        QImage image(60, 40, QImage::Format_RGB32);
        image.fill(Qt::red);
        QBuffer file(&picture);
        file.open(QIODevice::WriteOnly);
        image.save(&file, "PNG");
        pictureUrl = site().toString() + QStringLiteral("/api/avatar/7?v=1");
        connect(&server, &QTcpServer::newConnection, this, [this] {
            QTcpSocket* s = server.nextPendingConnection();
            auto data = std::make_shared<QByteArray>();
            connect(s, &QTcpSocket::readyRead, s, [this, s, data] {
                *data += s->readAll();
                const qsizetype head = data->indexOf("\r\n\r\n");
                if (head < 0) return;
                const QByteArray lower = data->left(head).toLower();
                const qsizetype at = lower.indexOf("content-length: ");
                const qsizetype size = at < 0 ? 0 : lower.mid(at + 16).split('\r').first().toInt();
                if (data->size() < head + 4 + size) return;
                if (offline) { s->abort(); return; }
                const auto [status, body] = answer(data->split(' ').value(1), lower, QUrlQuery(QString::fromLatin1(data->mid(head + 4, size))));
                s->write("HTTP/1.1 " + QByteArray::number(status) + " x\r\nConnection: close\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body);
                s->disconnectFromHost();
            });
        });
    }
    QUrl site() const { return QUrl(QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort())); }

private:
    std::pair<int, QByteArray> answer(const QByteArray& path, const QByteArray& head, const QUrlQuery& form) {
        if (path == "/api/oauth/token") {
            const bool renewal = form.queryItemValue(QStringLiteral("grant_type")) == QStringLiteral("refresh_token");
            if (form.queryItemValue(QStringLiteral("client_id")) != QStringLiteral("halfstar-studio")) return { 400, R"({"error":"invalid_client"})" };
            if (renewal && (!linked || form.queryItemValue(QStringLiteral("refresh_token")) != refresh)) { linked = false; return { 400, R"({"error":"invalid_grant"})" }; }
            renewals += renewal;
            linked = true;
            access = QStringLiteral("hsa_%1").arg(++m_count);
            refresh = QStringLiteral("hsr_%1").arg(m_count);
            return { 200, QJsonDocument(QJsonObject { { "access_token", access }, { "refresh_token", refresh }, { "expires_in", 3600 }, { "scope", "profile" } }).toJson() };
        }
        if (path == "/api/oauth/revoke") { linked = false; ++revoked; return { 200, "{}" }; }
        if (path == "/api/app/v1/me") {
            if (!linked || !head.contains("authorization: bearer " + access.toLatin1())) return { 401, R"({"error":"invalid_token"})" };
            ++reads;
            return { 200, QJsonDocument(QJsonObject { { "data", QJsonObject { { "id", 7 }, { "name", name }, { "profile_url", site().toString() + QStringLiteral("/member/7") },
                                                                             { "avatar_url", pictureUrl.isEmpty() ? QJsonValue() : QJsonValue(pictureUrl) } } } }).toJson() };
        }
        if (path.startsWith("/api/avatar/7")) return { 200, picture };
        return { 404, {} };
    }
    int m_count = 0;
};

static bool waitFor(const std::function<bool()>& done, int ms = 8000) {
    QEventLoop loop;
    QTimer often;
    QObject::connect(&often, &QTimer::timeout, &loop, [&] { if (done()) loop.quit(); });
    often.start(10);
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    if (!done()) loop.exec();
    return done();
}

int runOnlineSelfTest() {
    int failures = 0;
    auto check = [&](bool ok, const char* what) { fprintf(stderr, "%s %s\n", ok ? "PASS" : "FAIL", what); failures += !ok; };

    // ---- Secrets ----
    SecretStore::write(QStringLiteral("selftest"), QStringLiteral("clé secrète"));
    check(SecretStore::read(QStringLiteral("selftest")) == QStringLiteral("clé secrète"), "a secret is read back");
    SecretStore::write(QStringLiteral("selftest"), {});
    check(SecretStore::read(QStringLiteral("selftest")).isEmpty(), "a secret is forgotten");

    // ---- Sign-in ----
    QTcpServer tokens;
    tokens.listen(QHostAddress::LocalHost);
    QByteArray lastForm;
    int issued = 0;
    QObject::connect(&tokens, &QTcpServer::newConnection, [&] {
        QTcpSocket* s = tokens.nextPendingConnection();
        auto data = std::make_shared<QByteArray>();
        QObject::connect(s, &QTcpSocket::readyRead, s, [&, s, data] {
            *data += s->readAll();
            const int head = int(data->indexOf("\r\n\r\n"));
            if (head < 0) return;
            const int at = int(data->toLower().indexOf("content-length: "));
            const int size = at < 0 ? 0 : data->mid(at + 16, data->indexOf("\r\n", at) - at - 16).toInt();
            if (data->size() < head + 4 + size) return;
            lastForm = data->mid(head + 4, size);
            ++issued;
            const QByteArray body = "{\"access_token\":\"access" + QByteArray::number(issued) + "\",\"refresh_token\":\"refresh" + QByteArray::number(issued) + "\",\"expires_in\":1}";
            s->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body);
            s->disconnectFromHost();
        });
    });
    FakeBrowser browser;
    QDesktopServices::setUrlHandler(QStringLiteral("https"), &browser, "open");
    {
        OAuthAccount account({ QStringLiteral("selftest"), QUrl(QStringLiteral("https://example.test/authorize")), QUrl(QStringLiteral("http://127.0.0.1:%1/token").arg(tokens.serverPort())), {},
                               QStringLiteral("files read"), {}, 0, "Bearer ", [] { return QStringLiteral("id+1"); }, [] { return QStringLiteral("s&cret"); } });
        account.signOut();
        auto signIn = [&](QString* why) {
            bool result = false;
            QEventLoop loop;
            QTimer::singleShot(8000, &loop, &QEventLoop::quit);
            account.signIn([&](bool ok, const QString& e) { result = ok; if (why) *why = e; loop.quit(); });
            loop.exec();
            return result;
        };
        browser.refuse = true;
        check(!signIn(nullptr) && !account.connected(), "sign-in refused by the user");
        browser.refuse = false;
        browser.wrongState = true;      // someone else's answer first, then the real one
        check(signIn(nullptr) && account.connected(), "sign-in, ignoring an answer that is not ours");
        const QUrlQuery sent(QString::fromLatin1(lastForm));
        const QString challenge = QUrlQuery(browser.opened).queryItemValue(QStringLiteral("code_challenge"));
        const QByteArray verifier = sent.queryItemValue(QStringLiteral("code_verifier")).toLatin1();
        check(challenge.toLatin1() == QCryptographicHash::hash(verifier, QCryptographicHash::Sha256).toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals), "PKCE challenge matches the verifier");
        check(sent.queryItemValue(QStringLiteral("code"), QUrl::FullyDecoded) == QStringLiteral("code/1") && sent.queryItemValue(QStringLiteral("client_secret"), QUrl::FullyDecoded) == QStringLiteral("s&cret") &&
                  sent.queryItemValue(QStringLiteral("client_id"), QUrl::FullyDecoded) == QStringLiteral("id+1"), "values are encoded in the token request");
        QByteArray header;
        QEventLoop loop;
        QTimer::singleShot(1200, [&] {          // the first token has expired: it is renewed on its own
            account.withToken(QNetworkRequest(QUrl(QStringLiteral("https://example.test"))), [&](QNetworkRequest r) { header = r.rawHeader("Authorization"); loop.quit(); }, [&](bool, const QString&) { loop.quit(); });
        });
        QTimer::singleShot(8000, &loop, &QEventLoop::quit);
        loop.exec();
        check(header == "Bearer access2" && lastForm.contains("refresh_token=refresh1"), "an expired token is renewed");
        account.signOut();
        check(!account.connected(), "sign out");
    }
    QDesktopServices::unsetUrlHandler(QStringLiteral("https"));

    // ---- The Halfstar account ----
    {
        FakeHalfstar site;
        const QString id = QStringLiteral("selftest-halfstar");
        QDesktopServices::setUrlHandler(QStringLiteral("http"), &browser, "open");
        const auto open = [&] { return std::make_unique<HalfstarAccount>(nullptr, site.site(), id); };
        auto account = open();
        account->signOut();
        const int revokedBefore = site.revoked;
        browser.refuse = true;
        account->signIn();
        check(waitFor([&] { return !account->signingIn(); }) && !account->connected() && !account->error().isEmpty(), "Halfstar account: refused in the browser");
        browser.refuse = false;
        account->signIn();
        check(waitFor([&] { return account->connected() && !account->picture().isEmpty(); }) && account->name() == site.name && account->initial() == QStringLiteral("Z") && account->error().isEmpty(), "Halfstar account: signed in, with its name and picture");
        const QUrlQuery asked(browser.opened);
        check(browser.opened.path() == QStringLiteral("/oauth/authorize") && asked.queryItemValue(QStringLiteral("client_id")) == QStringLiteral("halfstar-studio") && asked.queryItemValue(QStringLiteral("scope")) == QStringLiteral("profile") && asked.queryItemValue(QStringLiteral("code_challenge_method")) == QStringLiteral("S256"), "Halfstar account: only the profile is asked for");
        const QImage picture(account->picture().toLocalFile());
        check(picture.width() == 256 && picture.height() == 256 && picture.pixelColor(128, 128) == QColor(Qt::red) && picture.pixelColor(2, 2).alpha() == 0, "Halfstar account: the picture is square, cut round");

        account = open();
        check(account->connected() && account->name() == site.name && !account->picture().isEmpty(), "Halfstar account: still there at the next start");
        const int reads = site.reads;
        account->refresh(false);
        waitFor([] { return false; }, 200);
        check(site.reads == reads, "Halfstar account: read once a day");
        site.name = QStringLiteral("Zoé");
        site.pictureUrl.clear();
        account->refresh();
        account->refresh();         // the token is renewed once for both: a second renewal would cut the access
        check(waitFor([&] { return site.reads == reads + 2; }) && waitFor([&] { return account->name() == site.name; }) && site.renewals == 1 && account->connected() && account->picture().isEmpty(), "Halfstar account: a new name, a picture that was removed, one renewal");
        site.pictureUrl = QStringLiteral("http://localhost:%1/api/avatar/7?v=2").arg(site.server.serverPort());
        account->refresh();
        check(waitFor([&] { return site.reads == reads + 3; }) && !waitFor([&] { return !account->picture().isEmpty(); }, 300), "Halfstar account: a picture from another site is left out");

        site.offline = true;
        account = open();
        account->refresh();
        waitFor([] { return false; }, 400);
        check(account->connected() && account->name() == site.name, "Halfstar account: kept without internet");
        site.offline = false;
        site.linked = false;        // the access was taken back on the site
        account = open();
        account->refresh();
        check(waitFor([&] { return !account->connected(); }) && account->name().isEmpty() && !account->error().isEmpty() && !open()->connected(), "Halfstar account: gone when the access was taken back");

        account->signIn();
        waitFor([&] { return !account->name().isEmpty(); });
        account->refresh();
        account->signOut();         // while an answer is on its way
        check(!account->connected() && waitFor([&] { return site.revoked > revokedBefore; }), "Halfstar account: signing out gives the access back");
        waitFor([] { return false; }, 200);
        check(!open()->connected() && account->name().isEmpty() && account->picture().isEmpty(), "Halfstar account: nothing is left of it");
        browser.silent = true;
        account->signIn();
        check(account->signingIn(), "Halfstar account: waiting for the browser");
        account->cancel();
        check(!account->signingIn() && account->error().isEmpty(), "Halfstar account: sign-in given up");
        browser.silent = false;
        QDesktopServices::unsetUrlHandler(QStringLiteral("http"));
    }

    // ---- Archives and registry ----
    QTemporaryDir temp;
    auto write = [&](const QString& path, const QByteArray& data) {
        QDir().mkpath(QFileInfo(temp.filePath(path)).absolutePath());
        QFile f(temp.filePath(path));
        f.open(QIODevice::WriteOnly);
        f.write(data);
    };
    auto fingerprint = [&](const QString& zip) { QFile f(zip); f.open(QIODevice::ReadOnly); return QString::fromLatin1(QCryptographicHash::hash(f.readAll(), QCryptographicHash::Sha256).toHex()); };
    const QByteArray big(300000, 'x');
    write(QStringLiteral("src/TestPack.hsplugin"), R"({"Name":"TestPack","Version":"1.0","Type":"Content","Provides":["sounds"]})");
    write(QStringLiteral("src/Content/Sounds/Clé été.wav"), big);
    QString error;
    const QString zip = temp.filePath(QStringLiteral("pack.zip")), plugins = temp.filePath(QStringLiteral("plugins"));
    check(archive::create(temp.filePath(QStringLiteral("src")), QStringLiteral("TestPack"), zip, &error), "zip a folder");
    RegistryEntry e;
    e.id = e.name = QStringLiteral("TestPack");
    e.kind = QStringLiteral("pack");
    e.sha256 = fingerprint(zip);
    check(Registry::installArchive(e, zip, plugins, &error) && QFile(plugins + QStringLiteral("/TestPack/Content/Sounds/Clé été.wav")).size() == big.size(), "install a pack");
    check(Registry::installArchive(e, zip, plugins, &error) && QDir(plugins).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot).size() == 1, "install it again over the first, leaving nothing behind");
    // What was in use during an update or a removal goes away at the next start
    QDir().mkpath(plugins + QStringLiteral("/TestPack.replaced/Content"));
    QDir().mkpath(plugins + QStringLiteral("/Gone.removed/Binaries"));
    PluginManager::tidy(plugins);
    check(QDir(plugins).entryList(QDir::Dirs | QDir::NoDotAndDotDot) == QStringList { QStringLiteral("TestPack") }, "what is left of a plugin is tidied");
    QDir(plugins).rename(QStringLiteral("TestPack"), QStringLiteral("TestPack.replaced"));
    PluginManager::tidy(plugins);
    check(QFileInfo::exists(plugins + QStringLiteral("/TestPack/TestPack.hsplugin")), "an update that was cut short puts the version before it back");
    RegistryEntry other = e;
    other.sha256 = QString(64, QLatin1Char('0'));
    check(!Registry::installArchive(other, zip, plugins, &error), "refuse a file that is not the one reviewed");
    write(QStringLiteral("src/Content/run.dll"), "MZ");
    archive::create(temp.filePath(QStringLiteral("src")), QStringLiteral("TestPack"), zip, &error);
    e.sha256 = fingerprint(zip);
    check(!Registry::installArchive(e, zip, plugins, &error) && !QFileInfo::exists(plugins + QStringLiteral("/TestPack/Content/run.dll")), "refuse a program in a pack");
    archive::create(temp.filePath(QStringLiteral("src")), QStringLiteral("../../evil"), zip, &error);
    check(!archive::extract(zip, temp.filePath(QStringLiteral("out")), 1 << 30, &error) && !QFileInfo::exists(temp.filePath(QStringLiteral("evil"))), "refuse a path that leaves the folder");
    archive::create(temp.filePath(QStringLiteral("src")), QStringLiteral("a"), zip, &error);
    check(!archive::extract(zip, temp.filePath(QStringLiteral("small")), 1000, &error), "refuse an archive larger than allowed");
    const auto entries = Registry::parse(R"({"format":"halfstar-registry","entries":[
        {"id":"Good","kind":"vst","page":"https://a.b"},{"id":"../Bad","kind":"vst","page":"https://a.b"},{"id":"NoHash","url":"https://a.b/c.zip"},
        {"id":"Http","kind":"vst","page":"http://a.b"}]})", &error);
    check(entries.size() == 1 && entries[0].id == QStringLiteral("Good"), "entries that break a rule are left out");
    return failures;
}

} // namespace halfstar

#include "OnlineSelfTest.moc"
