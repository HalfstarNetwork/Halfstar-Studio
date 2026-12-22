#pragma once
// The window of the plugin: how far, to which scale, and which tracks
#include "KeyChange.h"

#include <QObject>
#include <QVariantList>

namespace halfstar {

class KeyBoard : public QObject {
    Q_OBJECT
    Q_PROPERTY(int by READ by WRITE setBy NOTIFY changed)
    Q_PROPERTY(bool section READ section WRITE setSection NOTIFY changed)
    Q_PROPERTY(QString place READ place NOTIFY changed)             // "Bars 9 – 16"
    Q_PROPERTY(QString from READ from NOTIFY changed)               // "A minor", empty when the song has no key
    Q_PROPERTY(QString to READ to NOTIFY changed)
    Q_PROPERTY(QStringList scales READ scales NOTIFY changed)       // the first one: as it is
    Q_PROPERTY(int scale READ scale WRITE setScale NOTIFY changed)
    Q_PROPERTY(bool recordings READ recordings NOTIFY changed)      // some of the tracks that move are recorded
    Q_PROPERTY(QVariantList tracks READ tracks NOTIFY changed)      // [{ id, name, color, on }]
public:
    explicit KeyBoard(QObject* parent = nullptr) : QObject(parent) {}

    int by() const { return m_change.by; }
    void setBy(int by);
    bool section() const { return m_change.section; }
    void setSection(bool on);
    QString place() const { return m_place; }
    QString from() const;
    QString to() const;
    QStringList scales() const;
    int scale() const { return m_choice; }
    void setScale(int i);
    bool recordings() const;
    QVariantList tracks() const;

    void start();
    Q_INVOKABLE void toggleTrack(int track);
    Q_INVOKABLE void apply();

signals:
    void changed();
    void openRequested();

private:
    struct Target { int track; QString name; QColor color; bool on, recorded; };
    std::vector<Target> m_targets;
    std::vector<ScaleType> m_scales;
    keychange::Change m_change;
    int m_root = 0, m_choice = 0;
    ScaleType m_scale = ScaleType::None;
    QString m_place;
};

} // namespace halfstar
