#include "WinInstall.h"

#include <QDir>
#include <QFile>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>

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

void scheduleFolderRemoval(const QString& dir) {
#ifdef _WIN32
    // Wait two seconds for this process to exit, then delete the folder
    const QString native = QDir::toNativeSeparators(dir);
    QProcess::startDetached(QStringLiteral("cmd.exe"),
        { QStringLiteral("/c"), QStringLiteral("ping -n 3 127.0.0.1 >nul & rmdir /s /q \"%1\"").arg(native) });
#else
    Q_UNUSED(dir);
#endif
}

} // namespace halfstar::install
