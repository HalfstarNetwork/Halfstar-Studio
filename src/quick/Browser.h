#pragma once
// Sound browser (Qt Quick): places (sound libraries, user folders), the folder
// tree flattened into a list for a ListView, and the VST3 plugin list.
#include "core/Presets.h"

#include <QAbstractListModel>
#include <QVariantList>

namespace halfstar {

class BrowserModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(QVariantList places READ places NOTIFY placesChanged)   // [{name, path, header}]
    Q_PROPERTY(int placeIndex READ placeIndex NOTIFY placeChanged)
    Q_PROPERTY(QVariantList plugins READ plugins NOTIFY pluginsChanged) // [{name, vendor, path, instrument}]
    Q_PROPERTY(QString pluginInfo READ pluginInfo NOTIFY pluginsChanged)
    Q_PROPERTY(bool scanned READ scanned NOTIFY pluginsChanged)
    Q_PROPERTY(QString search READ search WRITE setSearch NOTIFY searchChanged)
    Q_PROPERTY(QStringList styles READ styles CONSTANT)                  // genres of the installed packs
    Q_PROPERTY(QVariantList instruments READ instruments NOTIFY instrumentsChanged)
    Q_PROPERTY(QString instrumentStyle READ instrumentStyle WRITE setInstrumentStyle NOTIFY instrumentsChanged)
public:
    enum Roles { PathRole = Qt::UserRole + 1, NameRole, DepthRole, IsDirRole, ExpandedRole, UrlRole, DetailRole, FavoriteRole };
    explicit BrowserModel(QObject* parent = nullptr);

    int rowCount(const QModelIndex& = {}) const override { return int(m_rows.size()); }
    QVariant data(const QModelIndex& idx, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QVariantList places() const { return m_places; }
    int placeIndex() const { return m_place; }
    QVariantList plugins() const { return m_plugins; }
    QString pluginInfo() const;
    bool scanned() const { return m_scanned; }

    Q_INVOKABLE void choosePlace(int index);
    Q_INVOKABLE void toggle(int row);
    Q_INVOKABLE void activate(int row);    // click: folder opens, sound previews
    Q_INVOKABLE void addToProject(int row); // double-click: new sampler track
    Q_INVOKABLE void toggleFavorite(int row);

    // Sounds, instruments and plugins share the search field
    QString search() const { return m_search; }
    void setSearch(const QString& s);
    QStringList styles() const { return m_styles; }

    // Instrument presets of every plugin: [{ kind, name, type, library, style, favorite }], sorted by type
    QVariantList instruments() const { return m_instruments; }
    QString instrumentStyle() const { return m_instrumentStyle; }
    void setInstrumentStyle(const QString& s);
    Q_INVOKABLE void previewInstrument(const QString& kind, const QString& name);
    Q_INVOKABLE void addInstrument(const QString& kind, const QString& name);
    Q_INVOKABLE void reloadInstruments();   // after presets were saved or deleted
    Q_INVOKABLE void toggleInstrumentFavorite(const QString& kind, const QString& name);

    Q_INVOKABLE void scanPlugins();
    Q_INVOKABLE void addPlugin(int index);
    Q_INVOKABLE void addFolder();          // another folder to search for VST3 plugins
    Q_INVOKABLE void ensureScanned();      // scans once, the first time the list is shown

signals:
    void placesChanged();
    void placeChanged();
    void pluginsChanged();
    void searchChanged();
    void instrumentsChanged();

private:
    struct Row { QString path; QString name; int depth; bool dir; bool expanded; QString detail; };
    // Every sound of the installed libraries, with what the search and the styles look at
    struct Sound { QString path, name, category, library, text; QStringList genres; };
    void indexSounds();
    void refresh();                 // rebuilds the rows after a new place or search
    void buildInstruments();
    void buildPlaces();
    void buildPlugins(const QVariantList& scanned);
    void filterPlugins();
    void setRoot(const QString& path);
    QList<Row> listDir(const QString& path, int depth) const;
    QVariantList m_places;
    int m_place = -1;
    QList<Row> m_rows;
    QVariantList m_plugins;
    QVariantList m_allPlugins;
    bool m_scanned = false;
    QList<Sound> m_sounds;
    QStringList m_styles;
    QStringList m_favorites;
    QString m_root;
    QString m_search;
    QList<presets::Preset> m_presets;
    QVariantList m_instruments;
    QString m_instrumentStyle;
};

} // namespace halfstar
