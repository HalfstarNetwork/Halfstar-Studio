#pragma once
// QML singleton "Meters": what the meters look at, and the new samples for them, sixty times a second
#include "audio/Scope.h"

#include <QObject>
#include <QVariantList>
#include <QColor>
#include <vector>

namespace halfstar {

class MeterFeed : public QObject {
    Q_OBJECT
    // [{ id, name }]: the track that is selected, the master, then every track
    Q_PROPERTY(QVariantList sources READ sources NOTIFY changed)
    Q_PROPERTY(int source READ source WRITE setSource NOTIFY changed)       // places in `sources`
    Q_PROPERTY(int other READ other WRITE setOther NOTIFY changed)          // 0: nothing to compare with
    Q_PROPERTY(QString name READ name NOTIFY changed)                       // of the track that is looked at
    Q_PROPERTY(bool paused READ paused WRITE setPaused NOTIFY changed)
    Q_PROPERTY(bool on READ on WRITE setOn NOTIFY changed)                  // the tab is on the screen
public:
    static MeterFeed& instance();

    static constexpr int SELECTED = -1;     // instead of the id of a track
    QVariantList sources() const { return m_sources; }
    int source() const { return placeOf(m_wanted); }
    void setSource(int place);
    int other() const { return m_other < 0 ? 0 : placeOf(m_other); }
    void setOther(int place);
    QString name() const { return m_name; }
    bool paused() const { return m_paused; }
    void setPaused(bool on);
    bool on() const { return m_on; }
    void setOn(bool on);

    // What came since the last time: 0 the track itself, 1 the one it is compared with
    const std::vector<Scope::Point>& fresh(int which) const { return m_fresh[which]; }
    QColor color(int which) const { return m_colors[which]; }
    bool compares() const { return m_other >= 0; }
    double ticksPerSample() const { return m_ticksPerSample; }

signals:
    void changed();
    void restarted();       // another track: what was drawn is out of date
    void fed();

private:
    MeterFeed();
    void rebuild();
    void read();
    int placeOf(int id) const;
    QVariantList m_sources;
    int m_wanted = 0, m_other = -1;         // master; a track, SELECTED, or nothing
    QString m_name;
    QColor m_colors[2];
    bool m_paused = false, m_on = false;
    unsigned m_seen[2] {};
    std::vector<Scope::Point> m_fresh[2];
    double m_ticksPerSample = 0.004;
};

} // namespace halfstar
