#include "OnlineSelfTest.h"
#include "net/Archive.h"
#include "net/OAuthAccount.h"
#include "core/PluginManager.h"
#include "net/Registry.h"
#include "net/SecretStore.h"

#include <QCryptographicHash>
#include <QDesktopServices>
#include <QDir>
#include <QEventLoop>
#include <QFile>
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
    bool wrongState = false, refuse = false;
public slots:
    void open(const QUrl& url) {
        opened = url;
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
