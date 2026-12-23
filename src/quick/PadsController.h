#pragma once
// The drum pads of one track, for its instrument tab (PadsPanel.qml)
#include <QObject>
#include <QString>
#include <QVariantList>
#include <functional>

namespace halfstar {

struct Track;

class PadsController : public QObject {
    Q_OBJECT
    Q_PROPERTY(int trackId READ trackId WRITE setTrackId NOTIFY changed)
    Q_PROPERTY(QVariantList pads READ pads NOTIFY changed)          // [{ name, note, empty, count, apart }], pad 1 first. apart: heard on a track of its own
    Q_PROPERTY(int selected READ selected WRITE select NOTIFY selectedChanged)
    Q_PROPERTY(QStringList kits READ kits NOTIFY kitsChanged)       // yours first, then those of the sound packs
    Q_PROPERTY(QVariantList params READ params NOTIFY selectedChanged)   // of the selected pad: [{ id, name, label, kind, choices }]
    Q_PROPERTY(QStringList sounds READ sounds NOTIFY soundsChanged)     // names of those of the selected pad
    Q_PROPERTY(int pick READ pick WRITE setPick NOTIFY soundsChanged)   // which one a hit plays
public:
    explicit PadsController(QObject* parent = nullptr);
    int trackId() const { return m_track; }
    void setTrackId(int id);
    QVariantList pads() const;
    int selected() const;
    void select(int pad);
    QStringList kits() const;
    QVariantList params() const;

    QStringList sounds() const;
    int pick() const;
    void setPick(int pick);

    Q_INVOKABLE void addSounds(const QStringList& items);   // to the selected pad, after those it has
    Q_INVOKABLE void addDialog();
    Q_INVOKABLE void removeSound(int index);
    Q_INVOKABLE void advance(int index);                    // one place earlier
    Q_INVOKABLE void play(int pad, bool on);
    Q_INVOKABLE void loadDialog();                       // a sound for the selected pad
    Q_INVOKABLE void setSound(int pad, const QString& item);
    Q_INVOKABLE void clear(int pad);
    Q_INVOKABLE void swap(int a, int b);                 // the notes that play them follow
    Q_INVOKABLE void loadKit(int index);
    Q_INVOKABLE void showKitMenu();                      // keep this kit, make one from a folder...
    Q_INVOKABLE void browse(int step);                   // the next sound of the folder on the selected pad, or the one before
    Q_INVOKABLE void showOutputs();                      // a menu: which pads have a track of their own

signals:
    void changed();
    void selectedChanged();
    void soundsChanged();
    void kitsChanged();

private:
    void saveKit();
    void tune();
    void folderKit(const QString& folder, bool shuffled);
    void change(const QString& label, const std::function<bool(Track&)>& fn);       // fn returns false to leave all as it was
    QStringList paths() const;
    int m_track = 0;
};

} // namespace halfstar
