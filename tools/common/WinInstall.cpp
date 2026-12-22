#include "WinInstall.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <algorithm>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <objbase.h>
#include <shlobj.h>
#include <shobjidl.h>
#endif

namespace halfstar::install {

static const char* kUninstallKey =
    "HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\HalfstarStudio";

QString defaultInstallDir() {
    QString base = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation); // %LOCALAPPDATA%
    if (base.isEmpty()) base = QDir::homePath();
    return QDir::toNativeSeparators(base + QStringLiteral("/Programs/Halfstar Studio"));
}

QString launcherExeName() {
#ifdef _WIN32
    return QStringLiteral("Halfstar Studio.exe");
#else
    return QStringLiteral("halfstar-launcher");
#endif
}

QString startMenuShortcut() {
    return QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation) + QStringLiteral("/Halfstar Studio.lnk");
}

QString desktopShortcut() {
    return QStandardPaths::writableLocation(QStandardPaths::DesktopLocation) + QStringLiteral("/Halfstar Studio.lnk");
}

bool createShortcut(const QString& lnkPath, const QString& target, const QString& workingDir,
                    const QString& description, QString* error) {
#ifdef _WIN32
    const HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    IShellLinkW* link = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW, reinterpret_cast<void**>(&link));
    bool ok = false;
    if (SUCCEEDED(hr)) {
        link->SetPath(reinterpret_cast<LPCWSTR>(QDir::toNativeSeparators(target).utf16()));
        link->SetWorkingDirectory(reinterpret_cast<LPCWSTR>(QDir::toNativeSeparators(workingDir).utf16()));
        link->SetDescription(reinterpret_cast<LPCWSTR>(description.utf16()));
        link->SetIconLocation(reinterpret_cast<LPCWSTR>(QDir::toNativeSeparators(target).utf16()), 0);
        IPersistFile* file = nullptr;
        if (SUCCEEDED(link->QueryInterface(IID_IPersistFile, reinterpret_cast<void**>(&file)))) {
            QDir().mkpath(QFileInfo(lnkPath).absolutePath());
            ok = SUCCEEDED(file->Save(reinterpret_cast<LPCWSTR>(QDir::toNativeSeparators(lnkPath).utf16()), TRUE));
            file->Release();
        }
        link->Release();
    }
    if (SUCCEEDED(init)) CoUninitialize();
    if (!ok && error) *error = QStringLiteral("Could not create the shortcut %1").arg(QDir::toNativeSeparators(lnkPath));
    return ok;
#else
    Q_UNUSED(lnkPath); Q_UNUSED(target); Q_UNUSED(workingDir); Q_UNUSED(description);
    if (error) *error = QStringLiteral("Shortcuts are only created on Windows.");
    return false;
#endif
}

void removeShortcuts() {
    QFile::remove(startMenuShortcut());
    QFile::remove(desktopShortcut());
}

void registerUninstall(const QString& installDir, const QString& version) {
#ifdef _WIN32
    QSettings reg(QString::fromLatin1(kUninstallKey), QSettings::NativeFormat);
    const QString launcher = QDir::toNativeSeparators(installDir + QLatin1Char('/') + launcherExeName());
    reg.setValue("DisplayName", QString::fromLatin1(kAppName));
    reg.setValue("DisplayVersion", version);
    reg.setValue("Publisher", QString::fromLatin1(kPublisher));
    reg.setValue("DisplayIcon", launcher);
    reg.setValue("InstallLocation", QDir::toNativeSeparators(installDir));
    reg.setValue("UninstallString", QStringLiteral("\"%1\" --uninstall").arg(launcher));
    reg.setValue("URLInfoAbout", QStringLiteral("https://github.com/%1").arg(QString::fromLatin1(kRepo)));
    reg.setValue("NoModify", 1);
    reg.setValue("NoRepair", 1);
#else
    Q_UNUSED(installDir); Q_UNUSED(version);
#endif
}

void unregisterUninstall() {
#ifdef _WIN32
    QSettings reg(QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall"), QSettings::NativeFormat);
    reg.remove(QStringLiteral("HalfstarStudio"));
#endif
}

QString installedDir() {
#ifdef _WIN32
    QSettings reg(QString::fromLatin1(kUninstallKey), QSettings::NativeFormat);
    return reg.value("InstallLocation").toString();
#else
    return {};
#endif
}

QStringList launcherFiles(const QString& dir) {
    QStringList out;
    QFile list(dir + QStringLiteral("/app/launcher/files.txt"));
    if (list.open(QIODevice::ReadOnly))
        for (const QString& line : QString::fromUtf8(list.readAll()).split(QLatin1Char('\n'))) {
            const QString name = QDir::cleanPath(line.section(QLatin1Char('\t'), 0, 0).trimmed());
            if (!name.isEmpty() && name != QStringLiteral(".") && !name.startsWith(QStringLiteral("..")) && QDir::isRelativePath(name) && !name.contains(QLatin1Char(':')) && !name.contains(QLatin1Char('"'))) out << name;
        }
    if (!out.isEmpty()) return out;
    // A version from before the list. Without a folder of its own, only the program is surely ours
    out << launcherExeName();
    if (QFileInfo(dir).fileName().compare(QString::fromLatin1(kAppName), Qt::CaseInsensitive) != 0) return out;
    QDirIterator it(dir, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext()) out << QDir(dir).relativeFilePath(it.next());
    out.removeDuplicates();
    return out;
}

void scheduleRemoval(const QString& dir, const QStringList& files) {
    if (dir.isEmpty() || QDir(dir).isRoot()) return;
    for (const char* own : { "app", "app.new", "app.old", "launcher.new", "launcher.old" }) QDir(dir + QLatin1Char('/') + QLatin1String(own)).removeRecursively();
    // The folders those files are in, the deepest first
    QStringList folders;
    for (const QString& f : files)
        for (QString at = QFileInfo(f).path(); !at.isEmpty() && at != QStringLiteral("."); at = QFileInfo(at).path()) if (!folders.contains(at)) folders << at;
    std::sort(folders.begin(), folders.end(), [](const QString& a, const QString& b) { return a.count(QLatin1Char('/')) > b.count(QLatin1Char('/')); });
#ifdef _WIN32
    const auto quoted = [&](const QString& name) {
        QString path = QDir::toNativeSeparators(name.isEmpty() ? dir : dir + QLatin1Char('/') + name);
        return QLatin1Char('"') + path.replace(QLatin1Char('%'), QStringLiteral("%%")) + QLatin1Char('"');
    };
    // This program cannot delete itself: a script waits until it is gone
    const QString program = quoted(launcherExeName());
    QString script = QStringLiteral("@echo off\r\nchcp 65001 >nul\r\nset tries=0\r\n:again\r\nping -n 2 127.0.0.1 >nul\r\ndel /f /q %1 2>nul\r\nset /a tries+=1\r\n"
                                    "if exist %1 if %tries% lss 60 goto again\r\n").arg(program);
    for (const QString& f : files) script += QStringLiteral("del /f /q %1 2>nul\r\n").arg(quoted(f));
    for (const QString& f : folders) script += QStringLiteral("rmdir %1 2>nul\r\n").arg(quoted(f));     // only if empty
    script += QStringLiteral("rmdir %1 2>nul\r\ndel \"%~f0\"\r\n").arg(quoted({}));
    const QString path = QDir::temp().filePath(QStringLiteral("halfstar-uninstall-%1.cmd").arg(QCoreApplication::applicationPid()));
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(script.toUtf8()) < 0) return;
    f.close();
    QProcess cmd;
    cmd.setProgram(QStringLiteral("cmd.exe"));
    cmd.setNativeArguments(QStringLiteral("/c \"\"%1\"\"").arg(QDir::toNativeSeparators(path)));    // cmd has its own rules for quotes
    cmd.setWorkingDirectory(QDir::tempPath());      // a folder in use cannot be deleted
    cmd.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* a) { a->flags |= CREATE_NO_WINDOW; });
    cmd.startDetached();
#else
    for (const QString& f : files) QFile::remove(dir + QLatin1Char('/') + f);
    for (const QString& f : folders) QDir().rmdir(dir + QLatin1Char('/') + f);
    QDir().rmdir(dir);
#endif
}

QString ownFolder(const QString& chosen) {
    QString dir = QDir::cleanPath(QDir::fromNativeSeparators(chosen.trimmed()));
    if (chosen.trimmed().isEmpty() || QDir::isRelativePath(dir)) dir = QDir::fromNativeSeparators(defaultInstallDir());
    const bool ours = QFileInfo::exists(dir + QStringLiteral("/app/version.txt")) || QFileInfo::exists(dir + QLatin1Char('/') + launcherExeName());
    if (!ours && !QDir(dir).isEmpty(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot)) dir = QDir(dir).filePath(QString::fromLatin1(kAppName));
    return dir;
}

} // namespace halfstar::install
