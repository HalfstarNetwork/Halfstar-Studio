// Halfstar Studio setup: installs the launcher (which downloads and updates the
// application) for the current user, creates shortcuts and the uninstall entry.
// It expects the launcher files in a "payload" folder next to this executable;
// the single-file bootstrapper extracts both before running it.
#include "../common/WinInstall.h"

#include <QApplication>
#include <QCheckBox>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QStackedWidget>
#include <QTimer>
#include <QVBoxLayout>

using namespace halfstar;

namespace {

const char* kStyle = R"(
QWidget { background: #131216; color: #f3efe8; font-family: "Segoe UI Variable Text", "Segoe UI", sans-serif; font-size: 10pt; }
QLabel[dim="true"] { color: #99949f; }
QLabel[title="true"] { font-size: 17pt; font-weight: 600; }
QLineEdit { background: #0f0e12; border: 1px solid #2c2b32; border-radius: 8px; padding: 7px 10px; }
QCheckBox { spacing: 8px; }
QCheckBox::indicator { width: 16px; height: 16px; border-radius: 5px; border: 1px solid #45434d; background: #0f0e12; }
QCheckBox::indicator:checked { background: #ff5f8f; border-color: #ff5f8f; }
QProgressBar { background: #0f0e12; border: none; border-radius: 4px; height: 8px; }
QProgressBar::chunk { border-radius: 4px; background: qlineargradient(x1:0,y1:0,x2:1,y2:0, stop:0 #ffb72b, stop:0.5 #ff5f8f, stop:1 #9a6bff); }
QPushButton { background: #29282f; border: 1px solid #2c2b32; border-radius: 8px; padding: 8px 18px; }
QPushButton:hover { background: #33323a; }
QPushButton#primary { border: none; color: white; font-weight: 600; padding: 9px 26px;
  background: qlineargradient(x1:0,y1:0,x2:1,y2:0, stop:0 #ffb72b, stop:0.5 #ff5f8f, stop:1 #9a6bff); }
)";

QString payloadDir() { return QCoreApplication::applicationDirPath() + QStringLiteral("/payload"); }

bool copyTree(const QString& from, const QString& to, const std::function<void(int, int)>& progress, QString* err) {
    QStringList files;
    QDirIterator it(from, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) files << it.next();
    int done = 0;
    for (const QString& src : files) {
        const QString dst = QDir(to).filePath(QDir(from).relativeFilePath(src));
        QDir().mkpath(QFileInfo(dst).absolutePath());
        QFile::remove(dst);
        if (!QFile::copy(src, dst)) {
            if (err) *err = QStringLiteral("Could not write %1.\nIs Halfstar Studio still running?").arg(QDir::toNativeSeparators(dst));
            return false;
        }
        progress(++done, int(files.size()));
    }
    return true;
}

class SetupWindow : public QWidget {
public:
    SetupWindow() {
        setWindowTitle(QStringLiteral("Install Halfstar Studio"));
        setWindowIcon(QIcon(QStringLiteral(":/icons/halfstar.png")));
        setFixedSize(600, 420);
        setStyleSheet(QString::fromLatin1(kStyle));
        auto* root = new QVBoxLayout(this);
        root->setContentsMargins(40, 22, 40, 28);
        auto* logo = new QLabel(this);
        QPixmap banner = QPixmap(QStringLiteral(":/icons/banner-light.png")).scaledToHeight(int(96 * devicePixelRatioF()), Qt::SmoothTransformation);
        banner.setDevicePixelRatio(devicePixelRatioF());
        logo->setPixmap(banner);
        logo->setAlignment(Qt::AlignCenter);
        root->addWidget(logo);
        root->addSpacing(12);
        m_pages = new QStackedWidget(this);
        root->addWidget(m_pages, 1);

        // Page 1: options
        auto* p1 = new QWidget;
        auto* l1 = new QVBoxLayout(p1);
        l1->setContentsMargins(0, 0, 0, 0);
        auto* intro = new QLabel(QStringLiteral("Free music production for beatmakers. The installer sets up the "
                                                "Halfstar Studio launcher, which downloads the latest version and keeps it up to date."), p1);
        intro->setWordWrap(true);
        intro->setProperty("dim", true);
        l1->addWidget(intro);
        l1->addSpacing(14);
        auto* where = new QLabel(QStringLiteral("Install location"), p1);
        l1->addWidget(where);
        auto* row = new QHBoxLayout;
        const QString existing = install::installedDir();
        m_dir = new QLineEdit(existing.isEmpty() ? install::defaultInstallDir() : existing, p1);
        auto* browse = new QPushButton(QStringLiteral("Change…"), p1);
        row->addWidget(m_dir, 1);
        row->addWidget(browse);
        l1->addLayout(row);
        m_desktop = new QCheckBox(QStringLiteral("Create a desktop shortcut"), p1);
        m_desktop->setChecked(true);
        l1->addWidget(m_desktop);
        auto* note = new QLabel(QStringLiteral("No administrator rights needed. About 60 MB will be downloaded."), p1);
        note->setProperty("dim", true);
        l1->addWidget(note);
        l1->addStretch(1);
        auto* actions = new QHBoxLayout;
        auto* cancel = new QPushButton(QStringLiteral("Cancel"), p1);
        auto* go = new QPushButton(existing.isEmpty() ? QStringLiteral("Install") : QStringLiteral("Reinstall"), p1);
        go->setObjectName("primary");
        go->setDefault(true);
        actions->addStretch(1);
        actions->addWidget(cancel);
        actions->addWidget(go);
        l1->addLayout(actions);
        m_pages->addWidget(p1);

        // Page 2: progress
        auto* p2 = new QWidget;
        auto* l2 = new QVBoxLayout(p2);
        l2->addStretch(1);
        m_status = new QLabel(QStringLiteral("Installing…"), p2);
        m_status->setAlignment(Qt::AlignCenter);
        l2->addWidget(m_status);
        m_bar = new QProgressBar(p2);
        m_bar->setTextVisible(false);
        m_bar->setFixedHeight(8);
        l2->addWidget(m_bar);
        l2->addStretch(1);
        m_pages->addWidget(p2);

        // Page 3: done
        auto* p3 = new QWidget;
        auto* l3 = new QVBoxLayout(p3);
        auto* done = new QLabel(QStringLiteral("You're all set"), p3);
        done->setProperty("title", true);
        done->setAlignment(Qt::AlignCenter);
        l3->addStretch(1);
        l3->addWidget(done);
        auto* doneText = new QLabel(QStringLiteral("Halfstar Studio is in your Start menu. Opening it now downloads the latest version."), p3);
        doneText->setWordWrap(true);
        doneText->setAlignment(Qt::AlignCenter);
        doneText->setProperty("dim", true);
        l3->addWidget(doneText);
        l3->addStretch(1);
        auto* finishRow = new QHBoxLayout;
        auto* close = new QPushButton(QStringLiteral("Close"), p3);
        auto* open = new QPushButton(QStringLiteral("Open Halfstar Studio"), p3);
        open->setObjectName("primary");
        finishRow->addStretch(1);
        finishRow->addWidget(close);
        finishRow->addWidget(open);
        l3->addLayout(finishRow);
        m_pages->addWidget(p3);

        connect(browse, &QPushButton::clicked, this, [this] {
            const QString d = QFileDialog::getExistingDirectory(this, QStringLiteral("Install location"), m_dir->text());
            if (!d.isEmpty()) m_dir->setText(QDir::toNativeSeparators(d + QStringLiteral("/Halfstar Studio")));
        });
        connect(cancel, &QPushButton::clicked, qApp, &QCoreApplication::quit);
        connect(go, &QPushButton::clicked, this, &SetupWindow::run);
        connect(close, &QPushButton::clicked, qApp, &QCoreApplication::quit);
        connect(open, &QPushButton::clicked, this, [this] {
            QProcess::startDetached(QDir(m_target).filePath(install::launcherExeName()), {}, m_target);
            QTimer::singleShot(200, qApp, &QCoreApplication::quit);
        });
    }

private:
    void run() {
        m_target = install::ownFolder(m_dir->text());
        if (!QFileInfo::exists(payloadDir())) {
            QMessageBox::critical(this, windowTitle(), QStringLiteral("The installer is incomplete (payload missing). Download it again."));
            return;
        }
        if (!QDir().mkpath(m_target)) {
            QMessageBox::critical(this, windowTitle(), QStringLiteral("Cannot create %1").arg(QDir::toNativeSeparators(m_target)));
            return;
        }
        m_dir->setText(QDir::toNativeSeparators(m_target));
        m_pages->setCurrentIndex(1);
        QString err;
        const bool ok = copyTree(payloadDir(), m_target, [this](int done, int total) {
            m_bar->setRange(0, total);
            m_bar->setValue(done);
            QCoreApplication::processEvents();
        }, &err);
        if (!ok) {
            QMessageBox::critical(this, windowTitle(), err);
            m_pages->setCurrentIndex(0);
            return;
        }
        m_status->setText(QStringLiteral("Creating shortcuts…"));
        const QString launcher = QDir(m_target).filePath(install::launcherExeName());
        install::createShortcut(install::startMenuShortcut(), launcher, m_target, QStringLiteral("Halfstar Studio"), nullptr);
        if (m_desktop->isChecked())
            install::createShortcut(install::desktopShortcut(), launcher, m_target, QStringLiteral("Halfstar Studio"), nullptr);
        QFile v(QDir(m_target).filePath(QStringLiteral("app/version.txt")));
        install::registerUninstall(m_target, v.open(QIODevice::ReadOnly) ? QString::fromUtf8(v.readAll()).trimmed() : QStringLiteral("0.0.0"));
        m_pages->setCurrentIndex(2);
    }

    QStackedWidget* m_pages;
    QLineEdit* m_dir;
    QCheckBox* m_desktop;
    QLabel* m_status;
    QProgressBar* m_bar;
    QString m_target;
};

} // namespace

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("Halfstar Studio Setup"));
    SetupWindow w;
    w.show();
    return app.exec();
}
