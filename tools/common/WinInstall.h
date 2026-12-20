#pragma once
// Per-user installation helpers shared by the setup and the launcher:
// shortcuts (Start menu, Desktop) and the "Apps & features" uninstall entry.
// Everything lives under HKEY_CURRENT_USER: no administrator rights needed.
#include <QString>

namespace halfstar::install {

constexpr const char* kAppName = "Halfstar Studio";
constexpr const char* kPublisher = "Halfstar";
constexpr const char* kRepo = "HalfstarNetwork/Halfstar-Studio";

QString defaultInstallDir();          // %LOCALAPPDATA%\Programs\Halfstar Studio
QString launcherExeName();            // "Halfstar Studio.exe" (the launcher)
QString startMenuShortcut();
QString desktopShortcut();

bool createShortcut(const QString& lnkPath, const QString& target, const QString& workingDir,
                    const QString& description, QString* error);
void removeShortcuts();

void registerUninstall(const QString& installDir, const QString& version);
void unregisterUninstall();
QString installedDir();               // from the registry, empty if not installed

// Removes the install folder once this process has exited (Windows only)
void scheduleFolderRemoval(const QString& dir);

} // namespace halfstar::install
