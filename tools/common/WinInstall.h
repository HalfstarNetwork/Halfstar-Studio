#pragma once
// Per-user installation helpers shared by the setup and the launcher:
// shortcuts (Start menu, Desktop) and the "Apps & features" uninstall entry.
// Everything lives under HKEY_CURRENT_USER: no administrator rights needed.
#include <QString>
#include <QStringList>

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

// Files of the launcher in the install folder, as the version that is installed lists them
QStringList launcherFiles(const QString& dir);
// Removes what was installed, once this process has exited, and the folder when nothing else is in
// it: somebody may have chosen a folder with other things
void scheduleRemoval(const QString& dir, const QStringList& launcherFiles);
// Where to install when this folder was chosen: a folder of its own
QString ownFolder(const QString& chosen);

} // namespace halfstar::install
