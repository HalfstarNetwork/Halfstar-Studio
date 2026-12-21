#pragma once
// Sound browser (Qt Quick): places (sound libraries, user folders), the folder
// tree flattened into a list for a ListView, and the VST3 plugin list.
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
public:
    enum Roles { PathRole = Qt::UserRole + 1, NameRole, DepthRole, IsDirRole, ExpandedRole, UrlRole };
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
    Q_INVOKABLE void scanPlugins();
    Q_INVOKABLE void addPlugin(int index);
    Q_INVOKABLE void addFolder();          // another folder to search for VST3 plugins
    Q_INVOKABLE void ensureScanned();      // scans once, the first time the list is shown

signals:
    void placesChanged();
    void placeChanged();
    void pluginsChanged();

private:
    struct Row { QString path; QString name; int depth; bool dir; bool expanded; };
    void buildPlaces();
    void buildPlugins(const QVariantList& scanned);
    void setRoot(const QString& path);
    QList<Row> listDir(const QString& path, int depth) const;
    QVariantList m_places;
    int m_place = -1;
    QList<Row> m_rows;
    QVariantList m_plugins;
    bool m_scanned = false;
};

} // namespace halfstar
