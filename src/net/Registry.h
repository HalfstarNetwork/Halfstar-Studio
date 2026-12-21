#pragma once
// The community registry: packs, presets and plugins listed in a public file that anyone can
// add to with a pull request (docs/registry in the repository). What is downloaded must match
// the fingerprint written there, and goes to the user's plugins folder.
#include <QJsonObject>
#include <QHash>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#include <functional>

class QNetworkAccessManager;
class QNetworkReply;

namespace halfstar {

struct RegistryEntry {
    QString id;              // folder name of the plugin once installed
    QString name, author, description, version, license;
    QString kind;            // "pack" (sounds, presets, grooves...), "plugin" (Halfstar, runs code), "vst" (made by others: its own page)
    QStringList genres;
    QString icon, color;
    QString page;            // web page
    QString url, sha256;     // archive; empty for "vst"
    qint64 size = 0;
    QStringList platforms;   // empty: all
    bool free = true, openSource = false;
    bool installable() const { return !url.isEmpty(); }
};

class Registry : public QObject {
    Q_OBJECT
public:
    static Registry& instance();
    static QString defaultUrl();

    const QList<RegistryEntry>& entries() const { return m_entries; }
    bool loading() const { return m_loading; }
    QString error() const { return m_error; }     // the list shown is then the last one received
    void refresh();
    const RegistryEntry* find(const QString& id) const;

    QString installedVersion(const QString& id) const;   // empty: not installed
    double progress(const QString& id) const;            // -1 when not being downloaded
    using Done = std::function<void(bool ok, const QString& message)>;
    void install(const QString& id, Done done);
    bool uninstall(const QString& id, QString* error);

    // Without the network, also used by the tests
    static QList<RegistryEntry> parse(const QByteArray& json, QString* error);
    static bool installArchive(const RegistryEntry& e, const QString& zip, const QString& pluginsDir, QString* error);

signals:
    void changed();

private:
    Registry();
    QNetworkAccessManager* m_network;
    QList<RegistryEntry> m_entries;
    bool m_loading = false;
    QString m_error;
    QHash<QString, double> m_progress;
};

} // namespace halfstar
