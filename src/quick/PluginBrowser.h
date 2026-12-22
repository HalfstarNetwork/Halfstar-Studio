#pragma once
// Plugins page of the Browser: Halfstar's own instruments and effects, then the VST3 plugins
// installed on the computer, filtered and grouped in sections of tiles.
#include <QObject>
#include <QStringList>
#include <QVariantList>

namespace halfstar {

class PluginBrowser : public QObject {
    Q_OBJECT
    // [{ title, items: [{ name, detail, description, instrument, item, icon, color, favorite, id }] }]
    Q_PROPERTY(QVariantList sections READ sections NOTIFY changed)
    // [{ key, name, count }]: kinds of plugin, then the families of effects
    Q_PROPERTY(QVariantList kinds READ kinds NOTIFY changed)
    Q_PROPERTY(QVariantList families READ families NOTIFY changed)
    Q_PROPERTY(QString kind READ kind WRITE setKind NOTIFY changed)       // all, instruments, effects, favorites, installed
    Q_PROPERTY(QString family READ family WRITE setFamily NOTIFY changed) // "" = every family
    Q_PROPERTY(QString search READ search WRITE setSearch NOTIFY changed)
    Q_PROPERTY(bool scanning READ scanning NOTIFY progress)
    Q_PROPERTY(QString scanText READ scanText NOTIFY progress)      // "Serum, 12 left"
    Q_PROPERTY(QString problems READ problems NOTIFY progress)      // those that could not be opened, and why
    Q_PROPERTY(QString folders READ folders NOTIFY changed)
public:
    explicit PluginBrowser(QObject* parent = nullptr);
    QVariantList sections() const { return m_sections; }
    QVariantList kinds() const;
    QVariantList families() const;
    QString kind() const { return m_kind; }
    void setKind(const QString& k);
    QString family() const { return m_family; }
    void setFamily(const QString& f);
    QString search() const { return m_search; }
    void setSearch(const QString& s);
    bool scanning() const;
    QString scanText() const;
    QString problems() const;
    QString folders() const;

    // In the background; the list fills as plugins are found
    Q_INVOKABLE void scan();                          // also tries again those that had a problem
    Q_INVOKABLE void ensureScanned();                 // once, the first time the page is shown
    Q_INVOKABLE void addFolder();
    Q_INVOKABLE void add(const QString& item);        // instrument: new track; effect: on the selected track
    Q_INVOKABLE void listen(const QString& item);     // Halfstar's instruments: plays a note
    Q_INVOKABLE void toggleFavorite(const QString& id);

signals:
    void changed();
    void progress();

private:
    struct Entry {
        QString id, name, vendor, description, family, item, icon, color;
        bool instrument = false, own = false;
    };
    bool matchesKind(const Entry& e, const QString& kind) const;
    bool matchesSearch(const Entry& e) const;
    void addOwn();
    void addInstalled();
    void rebuild();
    QList<Entry> m_entries;
    QVariantList m_sections;
    QStringList m_favorites;
    QString m_kind = QStringLiteral("all"), m_family, m_search;
    bool m_scanned = false;
};

} // namespace halfstar
