#pragma once
// Files of a shared project. What travels never holds a path of somebody's computer:
//   a sound    "asset:<sha256>/<name>"   found here, among our own sounds, or asked for
//   a plugin   "vst3:<file name>"        looked for among the plugins installed here
//   a SoundFont "bank:<file name>"       looked for where the last one was loaded from
#include <QHash>
#include <QMultiHash>
#include <QSet>
#include <QString>

namespace halfstar::sessions {

class SessionAssets {
public:
    explicit SessionAssets(const QString& folder) : m_folder(folder) {}

    QString soundRef(const QString& path);
    // Where the sound is; missing: where it will be waited for (nothing is there yet)
    QString soundPath(const QString& ref, bool* missing = nullptr);
    QString pluginRef(const QString& path) const;
    QString pluginPath(const QString& ref);

    static bool parse(const QString& ref, QString* hash, QString* name);
    bool has(const QString& hash) const { return m_files.contains(hash); }
    QString fileOf(const QString& hash) const { return m_files.value(hash); }
    QString placeFor(const QString& hash, const QString& name) const;
    void add(const QString& hash, const QString& path);     // it has arrived

    static bool allowed(const QString& name);               // a sound, by its name
    static QString hashOf(const QString& path);

private:
    void indexLibrary();
    QString bankPath(const QString& name);
    QString m_folder;
    struct Known { qint64 size, time; QString hash; };
    QHash<QString, Known> m_hashes;             // path -> what it holds
    QHash<QString, QString> m_files;            // hash -> path
    QHash<QString, QString> m_waiting;          // place where a missing sound is waited for -> its ref
    QMultiHash<QString, QString> m_library;     // file name -> sounds of our packs
    QHash<QString, QString> m_plugins;          // file name -> plugin
    QHash<QString, QString> m_banks;            // file name -> SoundFont
    bool m_indexed = false, m_scanned = false;
};

} // namespace halfstar::sessions
