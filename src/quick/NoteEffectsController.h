#pragma once
// QML type "NoteEffects": the note effects of one instrument track (see core/NoteEffects.h)
#include <QObject>
#include <QString>
#include <QVariantList>
#include <functional>

namespace halfstar {

struct Track;

class NoteEffectsController : public QObject {
    Q_OBJECT
    Q_PROPERTY(int trackId READ trackId WRITE setTrackId NOTIFY changed)
    // [{ uid, type, name, icon, color, enabled, known }]: known is false when its plugin is off
    Q_PROPERTY(QVariantList effects READ effects NOTIFY changed)
    Q_PROPERTY(int current READ current WRITE setCurrent NOTIFY currentChanged)     // uid of the one that is open, 0: none
    Q_PROPERTY(QVariantList types READ types CONSTANT)          // [{ type, name, tip, icon }]
    Q_PROPERTY(bool full READ full NOTIFY changed)
    Q_PROPERTY(QString notesFrom READ notesFrom NOTIFY changed)     // a layer: the track whose notes it plays
    Q_PROPERTY(int layers READ layers NOTIFY changed)               // how many tracks play the notes of this one
public:
    explicit NoteEffectsController(QObject* parent = nullptr);
    int trackId() const { return m_track; }
    void setTrackId(int id);
    QVariantList effects() const { return m_effects; }
    int current() const { return m_current; }
    void setCurrent(int uid);
    QVariantList types() const;
    bool full() const;
    QString notesFrom() const { return m_notesFrom; }
    int layers() const { return m_layers; }

    Q_INVOKABLE void add(const QString& type);
    Q_INVOKABLE void remove(int uid);
    Q_INVOKABLE void setEnabled(int uid, bool on);
    Q_INVOKABLE void move(int uid, int before);     // before the effect at this place, or at the end
    Q_INVOKABLE void showLayers();                  // the menu of layers, under the mouse
    Q_INVOKABLE void writeToClips();                // what is heard becomes the notes, and the effects go away

signals:
    void changed();
    void currentChanged();

private:
    void rebuild();
    bool edit(const QString& label, const std::function<bool(Track&)>& change);
    int m_track = 0, m_current = 0, m_layers = 0;
    QString m_notesFrom;
    QVariantList m_effects;
};

} // namespace halfstar
