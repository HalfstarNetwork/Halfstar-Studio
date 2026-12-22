#pragma once
// Sound browser (Qt Quick): places (sound libraries, user folders), the folder
// tree flattened into a list for a ListView, and instrument presets by style.
#include "core/Presets.h"
#include "core/SoundIndex.h"

#include <QAbstractListModel>
#include <QFileSystemWatcher>
#include <QThreadPool>
#include <QTimer>
#include <QSet>
#include <QVariantList>

namespace halfstar {

class BrowserModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(QVariantList places READ places NOTIFY placesChanged)   // [{name, path, header}]
    Q_PROPERTY(int placeIndex READ placeIndex NOTIFY placeChanged)
    Q_PROPERTY(QString search READ search WRITE setSearch NOTIFY searchChanged)
    // What is shown of a place: every sound, loops or single hits; in the key of the project
    Q_PROPERTY(int kind READ kind WRITE setKind NOTIFY filterChanged)
    Q_PROPERTY(bool inKey READ inKey WRITE setInKey NOTIFY filterChanged)
    Q_PROPERTY(QString projectKey READ projectKey NOTIFY projectKeyChanged)   // "A minor", "" when the project has none
    Q_PROPERTY(QString similarTo READ similarTo NOTIFY filterChanged)    // name of the sound whose neighbours are listed
    Q_PROPERTY(int pending READ pending NOTIFY pendingChanged)           // sounds that were not listened to yet
    Q_PROPERTY(bool more READ more NOTIFY moreChanged)                   // the search found more than what is listed
    // Listening: loops at the tempo and in the key of the project
    Q_PROPERTY(bool match READ match WRITE setMatch NOTIFY listeningChanged)
    Q_PROPERTY(double volume READ volume WRITE setVolume NOTIFY listeningChanged)
    Q_PROPERTY(QStringList styles READ styles CONSTANT)                  // genres of the installed packs
    Q_PROPERTY(QVariantList instruments READ instruments NOTIFY instrumentsChanged)
    Q_PROPERTY(QString instrumentStyle READ instrumentStyle WRITE setInstrumentStyle NOTIFY instrumentsChanged)
public:
    enum Roles { PathRole = Qt::UserRole + 1, NameRole, DepthRole, IsDirRole, ExpandedRole, UrlRole, DetailRole, FavoriteRole };
    explicit BrowserModel(QObject* parent = nullptr);
    ~BrowserModel() override;

    int rowCount(const QModelIndex& = {}) const override { return int(m_rows.size()); }
    QVariant data(const QModelIndex& idx, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QVariantList places() const { return m_places; }
    int placeIndex() const { return m_place; }

    Q_INVOKABLE void choosePlace(int index);
    Q_INVOKABLE void toggle(int row);
    Q_INVOKABLE void activate(int row);    // click: folder opens, sound previews
    Q_INVOKABLE void addToProject(int row); // double-click: new sampler track
    Q_INVOKABLE void toggleFavorite(int row);
    Q_INVOKABLE void removeFolder(int index);           // a place that was added with "Add a folder…"
    Q_INVOKABLE void findSimilar(int row);
    Q_INVOKABLE void closeSimilar();
    Q_INVOKABLE void useOnTrack(int row);               // on the selected track
    Q_INVOKABLE void showInFolder(int row);
    Q_INVOKABLE void stop();

    int kind() const { return m_kind; }
    void setKind(int k);
    bool inKey() const { return m_inKey; }
    void setInKey(bool on);
    QString projectKey() const { return m_projectKey; }
    QString similarTo() const;
    bool more() const { return m_more; }
    int pending() const { return SoundIndex::get().pending(); }
    bool match() const { return m_match; }
    void setMatch(bool on);
    double volume() const { return m_volume; }
    void setVolume(double v);

    // Sounds and instruments share the search field
    QString search() const { return m_search; }
    void setSearch(const QString& s);
    QStringList styles() const { return m_styles; }

    // Instrument presets of every plugin: [{ kind, name, type, library, style, favorite }], sorted by type.
    // The first ones are the instruments that the user made, with a `file`
    QVariantList instruments() const { return m_instruments; }
    QString instrumentStyle() const { return m_instrumentStyle; }
    void setInstrumentStyle(const QString& s);
    Q_INVOKABLE void previewInstrument(const QString& kind, const QString& name);
    Q_INVOKABLE void addInstrument(const QString& kind, const QString& name);
    Q_INVOKABLE void reloadInstruments();   // after presets were saved or deleted
    Q_INVOKABLE void toggleInstrumentFavorite(const QString& kind, const QString& name);
    Q_INVOKABLE void previewFile(const QString& file);
    Q_INVOKABLE void addFile(const QString& file, bool onSelectedTrack);
    Q_INVOKABLE void toggleFileFavorite(const QString& file);
    Q_INVOKABLE void showFile(const QString& file);
    Q_INVOKABLE void deleteOwnInstrument(const QString& file);  // asks first; to the trash

signals:
    void placesChanged();
    void placeChanged();
    void searchChanged();
    void instrumentsChanged();
    void filterChanged();
    void projectKeyChanged();
    void pendingChanged();
    void moreChanged();
    void listeningChanged();

private:
    struct Row { QString path; QString name; int depth; bool dir; bool expanded; QString detail; };
    // Every sound of the installed libraries, with what the search and the styles look at
    struct Sound { QString path, name, category, library, text; QStringList genres; };
    void indexSounds();
    bool isFlat() const { return !m_search.trimmed().isEmpty() || m_kind || m_inKey || !m_similar.isEmpty(); }     // a list, not a tree
    void refresh();                 // rebuilds the rows after a new place or search
    void buildInstruments();
    void buildPlaces();
    void setRoot(const QString& path);
    QList<Row> listDir(const QString& path, int depth) const;
    QList<Row> found();             // flat list: search, filters, neighbours of a sound
    bool passes(const QString& path);
    void moreIsKnown();
    void updateKey();
    QString detail(const Row& r) const;
    void play(const QString& path);
    // Files that come and go while the Browser is open
    void lookAtFolders();           // the sounds of the user's folders, in the background
    void watch();
    void filesChanged();
    void replaceRows(const QList<Row>& now);
    QList<Row> tree(const QString& path, int depth, const QSet<QString>& open) const;
    QStringList folders() const;    // added by the user
    QVariantList m_places;
    int m_place = -1;
    QList<Row> m_rows;
    QList<Sound> m_sounds, m_mine;  // of the packs, of the user's folders
    QThreadPool m_looking;
    QFileSystemWatcher m_watcher;
    QTimer m_filesTimer;
    bool m_more = false;
    QStringList m_styles;
    QStringList m_favorites;
    QString m_root;
    int m_kind = 0;
    bool m_inKey = false, m_match = true;
    double m_volume = 0.8;
    QString m_similar, m_projectKey;
    QStringList m_unknown;          // sounds that the filters could not judge
    QString m_search;
    QList<presets::Preset> m_presets;
    QVariantList m_instruments;
    QString m_instrumentStyle;
};

} // namespace halfstar
