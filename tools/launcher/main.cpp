// Halfstar Studio launcher: keeps the application up to date from GitHub
// Releases, then starts it. This is what the Start menu shortcut opens.
//
//   <install>/Halfstar Studio.exe   this launcher
//   <install>/app/                  the application (replaced on update)
//   <install>/app/version.txt       installed version
//
// Flags: --uninstall, --no-update, --selftest, anything else is forwarded to the app.
#include "../common/Release.h"
#include "../common/WinInstall.h"
#include "../common/Zip.h"

#include <QApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>
#include <QPainter>
#include <QPainterPath>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>
#include <QVBoxLayout>
#include <QVersionNumber>

using namespace halfstar;

namespace {

const char* kAssetName =
#ifdef _WIN32
    "HalfstarStudio-windows-x64.zip";
#else
    "HalfstarStudio-linux-x64.zip";
#endif

QString appDir() { return QCoreApplication::applicationDirPath() + QStringLiteral("/app"); }

QString appExe() {
#ifdef _WIN32
    return appDir() + QStringLiteral("/Halfstar Studio.exe");
#else
    return appDir() + QStringLiteral("/Halfstar Studio");
#endif
}

QVersionNumber installedVersion() {
    QFile f(appDir() + QStringLiteral("/version.txt"));
    if (!f.open(QIODevice::ReadOnly) || !QFileInfo::exists(appExe())) return {};
    return QVersionNumber::fromString(QString::fromUtf8(f.readAll()).trimmed());
}

const char* kStyle = R"(
QWidget { background: #131216; color: #f3efe8; font-family: "Segoe UI Variable Text", "Segoe UI", sans-serif; font-size: 10pt; }
QLabel#status { color: #99949f; }
QProgressBar { background: #0f0e12; border: none; border-radius: 4px; height: 8px; }
QProgressBar::chunk { border-radius: 4px; background: qlineargradient(x1:0,y1:0,x2:1,y2:0, stop:0 #ffb72b, stop:0.5 #ff5f8f, stop:1 #9a6bff); }
QPushButton { background: #29282f; border: 1px solid #2c2b32; border-radius: 8px; padding: 7px 16px; }
QPushButton:hover { background: #33323a; }
QPushButton#primary { border: none; color: white; font-weight: 600;
  background: qlineargradient(x1:0,y1:0,x2:1,y2:0, stop:0 #ffb72b, stop:0.5 #ff5f8f, stop:1 #9a6bff); }
)";

class LauncherWindow : public QWidget {
public:
    explicit LauncherWindow(QStringList forwarded, bool noUpdate)
        : m_forward(std::move(forwarded)), m_noUpdate(noUpdate) {
        setWindowTitle(QStringLiteral("Halfstar Studio"));
        setWindowIcon(QIcon(QStringLiteral(":/icons/halfstar.png")));
        setFixedSize(520, 300);
        setStyleSheet(QString::fromLatin1(kStyle));
        auto* l = new QVBoxLayout(this);
        l->setContentsMargins(36, 26, 36, 26);
        l->setSpacing(12);
        auto* logo = new QLabel(this);
        QPixmap banner = QPixmap(QStringLiteral(":/icons/banner-light.png")).scaledToHeight(int(112 * devicePixelRatioF()), Qt::SmoothTransformation);
        banner.setDevicePixelRatio(devicePixelRatioF());
        logo->setPixmap(banner);
        logo->setAlignment(Qt::AlignCenter);
        l->addWidget(logo);
        l->addStretch(1);
        m_status = new QLabel(QStringLiteral("Checking for updates…"), this);
        m_status->setObjectName("status");
        m_status->setAlignment(Qt::AlignCenter);
        l->addWidget(m_status);
        m_bar = new QProgressBar(this);
        m_bar->setTextVisible(false);
        m_bar->setRange(0, 0);
        m_bar->setFixedHeight(8);
        l->addWidget(m_bar);
        auto* row = new QHBoxLayout;
        m_retry = new QPushButton(QStringLiteral("Retry"), this);
        m_play = new QPushButton(QStringLiteral("Open Halfstar Studio"), this);
        m_play->setObjectName("primary");
        row->addStretch(1);
        row->addWidget(m_retry);
        row->addWidget(m_play);
        l->addLayout(row);
        m_retry->hide();
        m_play->hide();
        connect(m_retry, &QPushButton::clicked, this, [this] { m_retry->hide(); m_play->hide(); check(); });
        connect(m_play, &QPushButton::clicked, this, &LauncherWindow::launch);
        release::recover(QCoreApplication::applicationDirPath());
        QTimer::singleShot(0, this, &LauncherWindow::check);
    }

private:
    void setStatus(const QString& s) { m_status->setText(s); }

    void fail(const QString& msg) {
        setStatus(msg);
        m_bar->setRange(0, 1);
        m_bar->setValue(0);
        m_retry->show();
        offerInstalled(QStringLiteral("Open Halfstar Studio"));
    }

    // What is installed can be opened at any time: nobody waits for a slow network to make music
    void offerInstalled(const QString& label) {
        m_play->setText(label);
        m_play->setVisible(!installedVersion().isNull());
    }

    void check() {
        const bool installed = !installedVersion().isNull();
        if (m_noUpdate && installed) { launch(); return; }
        setStatus(QStringLiteral("Checking for updates…"));
        m_bar->setRange(0, 0);
        offerInstalled(QStringLiteral("Open now"));
        QNetworkRequest req(QUrl(QStringLiteral("https://api.github.com/repos/%1/releases/latest").arg(QString::fromLatin1(install::kRepo))));
        req.setRawHeader("User-Agent", "HalfstarStudio-Launcher");
        req.setRawHeader("Accept", "application/vnd.github+json");
        req.setTransferTimeout(installed ? 4000 : 15000);
        QNetworkReply* reply = m_net.get(req);
        m_reply = reply;
        connect(reply, &QNetworkReply::finished, this, [this, reply] {
            reply->deleteLater();
            if (m_launched) return;
            const QVersionNumber local = installedVersion();
            const auto latest = reply->error() == QNetworkReply::NoError ? release::parse(reply->readAll(), QString::fromLatin1(kAssetName)) : release::Release();
            // Offline, or nothing newer: just start what we have
            if (!local.isNull() && (!latest.valid() || local >= latest.version)) { launch(); return; }
            if (reply->error() != QNetworkReply::NoError) fail(QStringLiteral("Could not reach GitHub to download Halfstar Studio.\nCheck your internet connection."));
            else if (!latest.valid()) fail(QStringLiteral("No downloadable version was found yet."));
            else download(latest);
        });
    }

    void download(const release::Release& latest) {
        const QString version = latest.version.toString();
        const bool first = installedVersion().isNull();
        const QString title = first ? QStringLiteral("Downloading Halfstar Studio %1…").arg(version) : QStringLiteral("Updating to version %1…").arg(version);
        setStatus(title);
        offerInstalled(QStringLiteral("Update later"));
        m_bar->setRange(0, 1000);
        m_bar->setValue(0);
        QNetworkRequest req { QUrl(latest.url) };
        req.setRawHeader("User-Agent", "HalfstarStudio-Launcher");
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
        req.setTransferTimeout(30000);     // without a single byte
        QNetworkReply* reply = m_net.get(req);
        m_reply = reply;
        connect(reply, &QNetworkReply::downloadProgress, this, [this, title, size = latest.size](qint64 got, qint64 total) {
            if (total <= 0) total = size;
            if (total <= 0 || m_launched) return;
            m_bar->setValue(int(1000 * got / total));
            setStatus(QStringLiteral("%1  %2 of %3 MB").arg(title).arg(got / 1000000).arg((total + 999999) / 1000000));
        });
        connect(reply, &QNetworkReply::finished, this, [this, reply, latest, version] {
            reply->deleteLater();
            if (m_launched) return;
            if (reply->error() != QNetworkReply::NoError) {
                if (!installedVersion().isNull()) { launch(); return; }
                fail(QStringLiteral("The download failed: %1").arg(reply->errorString()));
                return;
            }
            const QByteArray archive = reply->readAll();
            if (!release::intact(latest, archive)) {
                fail(QStringLiteral("The download is damaged. Click Retry to download it again."));
                return;
            }
            install(archive, version);
        });
    }

    void install(const QByteArray& archive, const QString& version) {
        setStatus(QStringLiteral("Installing…"));
        m_play->hide();
        const QString base = QCoreApplication::applicationDirPath(), fresh = base + QStringLiteral("/app.new");
        QDir(fresh).removeRecursively();
        QString err;
        if (!zip::extract(archive, fresh, [this](int done, int total) {
                m_bar->setValue(1000 * done / std::max(1, total));
                QCoreApplication::processEvents();
                return isVisible() || isMinimized();        // closed: the update is for another time
            }, &err)) {
            QDir(fresh).removeRecursively();
            fail(err);
            return;
        }
        QFile v(fresh + QStringLiteral("/version.txt"));
        if (!v.open(QIODevice::WriteOnly) || v.write(version.toUtf8()) < 0 || !v.flush()) {
            fail(QStringLiteral("Could not write the update. Is the disk full?"));
            return;
        }
        v.close();
        if (!release::swap(base, &err)) { fail(err); return; }
        // From the next start on. When it cannot be done, this launcher goes on doing its work
        release::renewLauncher(base, &err);
        install::registerUninstall(base, version);
        launch();
    }

    void launch() {
        if (m_launched) return;
        if (!QFileInfo::exists(appExe())) { fail(QStringLiteral("Halfstar Studio is not installed yet.")); return; }
        setStatus(QStringLiteral("Opening Halfstar Studio…"));
        if (!QProcess::startDetached(appExe(), m_forward, appDir())) {
            fail(QStringLiteral("Could not start Halfstar Studio."));
            return;
        }
        m_launched = true;
        m_play->hide();
        m_retry->hide();
        if (m_reply) m_reply->abort();      // an update that was put off
        QTimer::singleShot(300, qApp, &QCoreApplication::quit);
    }

    QNetworkAccessManager m_net;
    QStringList m_forward;
    bool m_noUpdate = false;
    bool m_launched = false;
    QPointer<QNetworkReply> m_reply;
    QLabel* m_status;
    QProgressBar* m_bar;
    QPushButton* m_retry;
    QPushButton* m_play;
};

int uninstall() {
    const auto r = QMessageBox::question(nullptr, QStringLiteral("Uninstall Halfstar Studio"),
        QStringLiteral("Remove Halfstar Studio from this computer?\n\nYour projects, recordings and exports in "
                       "Music\\Halfstar Studio are kept."));
    if (r != QMessageBox::Yes) return 0;
    // While it runs, its files cannot be deleted
    const QString base = QCoreApplication::applicationDirPath();
    const QStringList files = install::launcherFiles(base);
    while (QFileInfo::exists(appDir()) && !QDir().rename(appDir(), base + QStringLiteral("/app.old"))) {
        QDir(base + QStringLiteral("/app.old")).removeRecursively();
        if (QDir().rename(appDir(), base + QStringLiteral("/app.old"))) break;
        if (QMessageBox::warning(nullptr, QStringLiteral("Uninstall Halfstar Studio"), QStringLiteral("Halfstar Studio is open. Close it, then click Retry."),
                                 QMessageBox::Retry | QMessageBox::Cancel) != QMessageBox::Retry) return 0;
    }
    install::removeShortcuts();
    install::unregisterUninstall();
    install::scheduleRemoval(base, files);
    QMessageBox::information(nullptr, QStringLiteral("Halfstar Studio"), QStringLiteral("Halfstar Studio has been removed."));
    return 0;
}

int selfTest() {
    int failures = 0;
    const auto check = [&](bool ok, const char* what) { fprintf(stderr, "%s %s\n", ok ? "PASS" : "FAIL", what); failures += !ok; };
    const QByteArray archive = "not really an archive";
    const QByteArray hash = QCryptographicHash::hash(archive, QCryptographicHash::Sha256).toHex();
    const auto r = release::parse(R"({"tag_name":"v2026.1.10","assets":[{"name":"other.zip","browser_download_url":"x","size":1},
        {"name":"app.zip","browser_download_url":"https://example.com/app.zip","size":21,"digest":"sha256:)" + hash + R"("}]})", QStringLiteral("app.zip"));
    check(r.valid() && r.version == QVersionNumber(2026, 1, 10) && r.version > QVersionNumber(2026, 1, 9) && r.url.endsWith(QStringLiteral("app.zip")), "the latest release is read");
    check(release::intact(r, archive) && !release::intact(r, archive.chopped(1)) && !release::intact(r, "not really an archivE"), "a damaged download is refused");
    check(!release::parse("<html>", QStringLiteral("app.zip")).valid(), "an answer that is not a release is ignored");

    QTemporaryDir dir;
    const auto write = [&](const QString& folder, const char* text) {
        QDir(dir.path()).mkpath(folder);
        QFile f(dir.filePath(folder + QStringLiteral("/version.txt")));
        if (f.open(QIODevice::WriteOnly)) f.write(text);
    };
    const auto read = [&] { QFile f(dir.filePath(QStringLiteral("app/version.txt"))); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); };
    QString error;
    write(QStringLiteral("app"), "1");
    write(QStringLiteral("app.new"), "2");
    check(release::swap(dir.path(), &error) && read() == "2" && !QFileInfo::exists(dir.filePath(QStringLiteral("app.old"))), "an update replaces the version before it");
    check(!release::swap(dir.path(), &error) && !error.isEmpty() && read() == "2", "an update that fails leaves the version that works");
    QDir(dir.path()).rename(QStringLiteral("app"), QStringLiteral("app.old"));
    release::recover(dir.path());
    check(read() == "2", "after a power cut in the middle, the previous version is put back");

    // The launcher replaces itself
    const auto file = [&](const QString& path, const char* text) {
        QDir().mkpath(QFileInfo(dir.filePath(path)).absolutePath());
        QFile f(dir.filePath(path));
        if (f.open(QIODevice::WriteOnly)) f.write(text);
    };
    const auto text = [&](const QString& path) { QFile f(dir.filePath(path)); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("-"); };
    file(QStringLiteral("Launcher.exe"), "old program");
    file(QStringLiteral("Qt.dll"), "old library");
    file(QStringLiteral("platforms/windows.dll"), "same");
    check(!release::renewLauncher(dir.path(), &error) && error.isEmpty(), "a version without its launcher changes nothing");
    file(QStringLiteral("app/Qt.dll"), "new library");
    file(QStringLiteral("app/platforms/windows.dll"), "same");
    file(QStringLiteral("app/launcher/Launcher.exe"), "new program");
    file(QStringLiteral("app/launcher/extra/New.dll"), "added");
    file(QStringLiteral("app/launcher/files.txt"), "Launcher.exe\tlauncher/Launcher.exe\r\nQt.dll\tQt.dll\nplatforms/windows.dll\tplatforms/windows.dll\nextra/New.dll\tlauncher/extra/New.dll\nGone.dll\tGone.dll\n");
    check(!release::renewLauncher(dir.path(), &error) && !error.isEmpty() && text(QStringLiteral("Launcher.exe")) == "old program" && text(QStringLiteral("Qt.dll")) == "old library", "a launcher that is not complete is not installed");
    file(QStringLiteral("app/launcher/files.txt"), "Launcher.exe\tlauncher/Launcher.exe\r\nQt.dll\tQt.dll\nplatforms/windows.dll\tplatforms/windows.dll\nextra/New.dll\tlauncher/extra/New.dll\n");
    check(release::renewLauncher(dir.path(), &error) && text(QStringLiteral("Launcher.exe")) == "new program" && text(QStringLiteral("Qt.dll")) == "new library" && text(QStringLiteral("extra/New.dll")) == "added"
          && text(QStringLiteral("launcher.old/Launcher.exe")) == "old program" && !QFileInfo::exists(dir.filePath(QStringLiteral("launcher.old/platforms"))), "the launcher is replaced by the one of the new version");
    check(!release::renewLauncher(dir.path(), &error) && error.isEmpty(), "once");
    release::recover(dir.path());
    check(!QFileInfo::exists(dir.filePath(QStringLiteral("launcher.old"))) && text(QStringLiteral("Launcher.exe")) == "new program", "the one before is deleted at the next start");
    file(QStringLiteral("app/launcher/files.txt"), "../outside.txt\tQt.dll\n");
    check(!release::renewLauncher(dir.path(), &error) && !error.isEmpty() && !QFileInfo::exists(dir.filePath(QStringLiteral("../outside.txt"))), "nothing is written outside of its folder");
    // Uninstalling: all that is ours, nothing else
    {
        const QString home = dir.filePath(QStringLiteral("Chosen & 100% mine"));
        const auto put = [&](const QString& name) { QDir().mkpath(QFileInfo(home + QLatin1Char('/') + name).absolutePath()); QFile f(home + QLatin1Char('/') + name); if (f.open(QIODevice::WriteOnly)) f.write("x"); };
        for (const char* name : { "Qt.dll", "platforms/windows.dll", "app/Halfstar.dll", "app.old/Old.dll", "My song.txt" }) put(QLatin1String(name));
        put(install::launcherExeName());
        put(QStringLiteral("app/launcher/files.txt"));
        { QFile f(home + QStringLiteral("/app/launcher/files.txt")); if (f.open(QIODevice::WriteOnly)) f.write((install::launcherExeName() + QStringLiteral("\ta\nQt.dll\tb\nplatforms/windows.dll\tc\n../outside\td\n")).toUtf8()); }
        const QStringList files = install::launcherFiles(home);
        check(files.size() == 3, "what the launcher is made of is known");
        const auto left = [&] { QStringList l; QDirIterator it(home, QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot, QDirIterator::Subdirectories); while (it.hasNext()) l << QDir(home).relativeFilePath(it.next()); return l; };
        install::scheduleRemoval(home, files);
        for (int i = 0; i < 100 && left().size() > 1; ++i) QThread::msleep(100);
        check(left() == QStringList { QStringLiteral("My song.txt") }, "uninstalling leaves the files of the user");
        QFile::remove(home + QStringLiteral("/My song.txt"));
        put(install::launcherExeName());
        install::scheduleRemoval(home, { install::launcherExeName() });
        for (int i = 0; i < 100 && QFileInfo::exists(home); ++i) QThread::msleep(100);
        check(!QFileInfo::exists(home), "and no folder when there are none");
        QDir().mkpath(home);
        const bool empty = install::ownFolder(home) == home;
        put(QStringLiteral("My song.txt"));
        check(empty && install::ownFolder(home) == home + QStringLiteral("/Halfstar Studio"), "a folder with other files is not taken over by the installer");
    }
    // What all of this rests on
    const QString self = QCoreApplication::applicationFilePath(), aside = self + QStringLiteral(".moved");
    check(QFile::rename(self, aside) && !QFileInfo::exists(self) && QFile::rename(aside, self), "a program that runs can be moved");
    fprintf(stderr, failures ? "SELFTEST FAILED\n" : "SELFTEST OK\n");
    return failures ? 1 : 0;
}

} // namespace

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("Halfstar Studio Launcher"));
    QApplication::setOrganizationName(QStringLiteral("Halfstar"));
    QStringList args = QApplication::arguments().mid(1);
    if (args.contains(QStringLiteral("--uninstall"))) return uninstall();
    if (args.contains(QStringLiteral("--selftest"))) return selfTest();
    const bool noUpdate = args.removeAll(QStringLiteral("--no-update")) > 0;
    LauncherWindow w(args, noUpdate);
    w.show();
    return app.exec();
}
