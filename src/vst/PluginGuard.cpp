#include "PluginGuard.h"

#include <QCoreApplication>
#include <QCursor>
#include <QDateTime>
#include <QFileInfo>
#include <QGuiApplication>
#include <QSettings>
#include <QThread>
#include <QVariantMap>

#ifdef _WIN32
#include <windows.h>
#else
#include <cerrno>
#include <csignal>
#endif

namespace halfstar::guard {

static const QString kOpening = QStringLiteral("plugins/opening"), kHeld = QStringLiteral("plugins/held");

// Another window of the application may be opening one right now
static bool runs(qint64 process) {
    if (process <= 0 || process == QCoreApplication::applicationPid()) return false;
#ifdef _WIN32
    const HANDLE h = OpenProcess(SYNCHRONIZE, FALSE, DWORD(process));
    if (!h) return false;
    const bool alive = WaitForSingleObject(h, 0) == WAIT_TIMEOUT;
    CloseHandle(h);
    return alive;
#else
    return ::kill(pid_t(process), 0) == 0 || errno == EPERM;
#endif
}

// "C:/Shell.dll#1234": one plugin of a file that has many
static qint64 stampOf(const QString& path) {
    QFileInfo file(path);
    if (!file.exists()) file.setFile(path.left(path.lastIndexOf(QLatin1Char('#'))));
    return file.lastModified().toSecsSinceEpoch();
}

void begin() {
    QSettings s;
    const QVariantMap left = s.value(kOpening).toMap();
    const QString path = left.value(QStringLiteral("path")).toString();
    if (path.isEmpty() || runs(left.value(QStringLiteral("process")).toLongLong())) return;
    QVariantMap held = s.value(kHeld).toMap();
    held[path] = stampOf(path);
    s.setValue(kHeld, held);
    s.remove(kOpening);
}

bool isHeld(const QString& path) {
    const QVariantMap held = QSettings().value(kHeld).toMap();
    return held.contains(path) && held.value(path).toLongLong() == stampOf(path);
}

void release() { QSettings().remove(kHeld); }

Opening::Opening(const QString& path) {
    QSettings s;
    s.setValue(kOpening, QVariantMap { { QStringLiteral("path"), path }, { QStringLiteral("process"), QCoreApplication::applicationPid() } });
    s.sync();       // written now: the next line may be the last one
    if (qApp && QThread::currentThread() == qApp->thread()) QGuiApplication::setOverrideCursor(Qt::WaitCursor);
}
Opening::~Opening() {
    QSettings s;
    s.remove(kOpening);
    s.sync();
    if (qApp && QThread::currentThread() == qApp->thread()) QGuiApplication::restoreOverrideCursor();
}

} // namespace halfstar::guard
