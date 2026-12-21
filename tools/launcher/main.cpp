// Halfstar Studio launcher: keeps the application up to date from GitHub
// Releases, then starts it. This is what the Start menu shortcut opens.
//
//   <install>/Halfstar Studio.exe   this launcher
//   <install>/app/                  the application (replaced on update)
//   <install>/app/version.txt       installed version
//
// Flags: --uninstall, --no-update, anything else is forwarded to the app.
#include "../common/WinInstall.h"
#include "../common/Zip.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPainter>
#include <QPainterPath>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QSaveFile>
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
        QTimer::singleShot(0, this, &LauncherWindow::check);
    }

private:
    void setStatus(const QString& s) { m_status->setText(s); }

    void fail(const QString& msg) {
        setStatus(msg);
        m_bar->setRange(0, 1);
        m_bar->setValue(0);
        m_retry->show();
        m_play->setVisible(!installedVersion().isNull());
    }

    void check() {
        if (m_noUpdate && !installedVersion().isNull()) { launch(); return; }
        setStatus(QStringLiteral("Checking for updates…"));
        m_bar->setRange(0, 0);
        QNetworkRequest req(QUrl(QStringLiteral("https://api.github.com/repos/%1/releases/latest").arg(QString::fromLatin1(install::kRepo))));
        req.setRawHeader("User-Agent", "HalfstarStudio-Launcher");
        req.setRawHeader("Accept", "application/vnd.github+json");
        req.setTransferTimeout(10000);
        QNetworkReply* reply = m_net.get(req);
        connect(reply, &QNetworkReply::finished, this, [this, reply] {
            reply->deleteLater();
            const QVersionNumber local = installedVersion();
            if (reply->error() != QNetworkReply::NoError) {
                // Offline: just start what we have
                if (!local.isNull()) { launch(); return; }
                fail(QStringLiteral("Could not reach GitHub to download Halfstar Studio.\nCheck your internet connection."));
                return;
            }
            const QJsonObject rel = QJsonDocument::fromJson(reply->readAll()).object();
            const QVersionNumber remote = QVersionNumber::fromString(rel["tag_name"].toString().remove(QLatin1Char('v')));
            QString url;
            qint64 size = 0;
            for (const auto& a : rel["assets"].toArray()) {
                const QJsonObject o = a.toObject();
                if (o["name"].toString() == QString::fromLatin1(kAssetName)) {
                    url = o["browser_download_url"].toString();
                    size = qint64(o["size"].toDouble());
                }
            }
            if (url.isEmpty() || remote.isNull()) {
                if (!local.isNull()) { launch(); return; }
                fail(QStringLiteral("No downloadable version was found yet."));
                return;
            }
            if (!local.isNull() && local >= remote) { launch(); return; }
            download(url, size, remote.toString());
        });
    }

    void download(const QString& url, qint64 size, const QString& version) {
        setStatus(installedVersion().isNull() ? QStringLiteral("Downloading Halfstar Studio %1…").arg(version)
                                              : QStringLiteral("Updating to version %1…").arg(version));
        m_bar->setRange(0, 1000);
        m_bar->setValue(0);
        QNetworkRequest req { QUrl(url) };
        req.setRawHeader("User-Agent", "HalfstarStudio-Launcher");
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
        QNetworkReply* reply = m_net.get(req);
        connect(reply, &QNetworkReply::downloadProgress, this, [this, size](qint64 got, qint64 total) {
            if (total <= 0) total = size;
            if (total > 0) m_bar->setValue(int(1000 * got / total));
        });
        connect(reply, &QNetworkReply::finished, this, [this, reply, version] {
            reply->deleteLater();
            if (reply->error() != QNetworkReply::NoError) {
                if (!installedVersion().isNull()) { launch(); return; }
                fail(QStringLiteral("The download failed: %1").arg(reply->errorString()));
                return;
            }
            install(reply->readAll(), version);
        });
    }

    void install(const QByteArray& archive, const QString& version) {
        setStatus(QStringLiteral("Installing…"));
        const QString base = QCoreApplication::applicationDirPath();
        const QString fresh = base + QStringLiteral("/app.new");
        const QString old = base + QStringLiteral("/app.old");
        QDir(fresh).removeRecursively();
        QDir(old).removeRecursively();
        QString err;
        if (!zip::extract(archive, fresh, [this](int done, int total) {
                m_bar->setValue(1000 * done / std::max(1, total));
                QCoreApplication::processEvents();
                return true;
            }, &err)) {
            fail(err);
            return;
        }
        QFile v(fresh + QStringLiteral("/version.txt"));
        if (v.open(QIODevice::WriteOnly)) v.write(version.toUtf8());
        v.close();
        if (QFileInfo::exists(appDir()) && !QDir().rename(appDir(), old)) {
            fail(QStringLiteral("Close Halfstar Studio, then click Retry to finish the update."));
            return;
        }
        if (!QDir().rename(fresh, appDir())) {
            QDir().rename(old, appDir()); // roll back
            fail(QStringLiteral("Could not finish installing the update."));
            return;
        }
        QDir(old).removeRecursively();
        install::registerUninstall(base, version);
        launch();
    }

    void launch() {
        if (!QFileInfo::exists(appExe())) { fail(QStringLiteral("Halfstar Studio is not installed yet.")); return; }
        setStatus(QStringLiteral("Opening Halfstar Studio…"));
        if (!QProcess::startDetached(appExe(), m_forward, appDir())) {
            fail(QStringLiteral("Could not start Halfstar Studio."));
            return;
        }
        QTimer::singleShot(300, qApp, &QCoreApplication::quit);
    }

    QNetworkAccessManager m_net;
    QStringList m_forward;
    bool m_noUpdate = false;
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
    install::removeShortcuts();
    install::unregisterUninstall();
    install::scheduleFolderRemoval(QCoreApplication::applicationDirPath());
    QMessageBox::information(nullptr, QStringLiteral("Halfstar Studio"), QStringLiteral("Halfstar Studio has been removed."));
    return 0;
}

} // namespace

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("Halfstar Studio Launcher"));
    QApplication::setOrganizationName(QStringLiteral("Halfstar"));
    QStringList args = QApplication::arguments().mid(1);
    if (args.contains(QStringLiteral("--uninstall"))) return uninstall();
    const bool noUpdate = args.removeAll(QStringLiteral("--no-update")) > 0;
    LauncherWindow w(args, noUpdate);
    w.show();
    return app.exec();
}
