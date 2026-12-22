// What GitHub says about the latest release, and the folders of an update. Without a window: the
// launcher checks it with --selftest.
#pragma once
#include <QByteArray>
#include <QString>
#include <QVersionNumber>

namespace halfstar::release {

struct Release {
    QVersionNumber version;
    QString url;            // of the archive for this system, empty when there is none
    qint64 size = 0;
    QByteArray sha256;      // in hexadecimal, empty when GitHub does not give it
    bool valid() const { return !version.isNull() && !url.isEmpty(); }
};
Release parse(const QByteArray& json, const QString& assetName);

// The archive is complete, and is the one that was published
bool intact(const Release& release, const QByteArray& archive);

// An update goes from app.new to app, and the previous version waits in app.old. When the computer
// stopped in the middle, the previous version is put back.
void recover(const QString& base);
bool swap(const QString& base, QString* error);

// The application comes with the launcher of its version: app/launcher/files.txt has one line for
// each of its files, "where it goes<tab>where it is in app". Those that changed replace the ones in
// use, which wait in launcher.old until the next start: a program that runs can be moved, not
// deleted. All of them are replaced, or none. False: nothing changed, and error says why, or is
// empty when the launcher was already the right one
bool renewLauncher(const QString& base, QString* error);

} // namespace halfstar::release
