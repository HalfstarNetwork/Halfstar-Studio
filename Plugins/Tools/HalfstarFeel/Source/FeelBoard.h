#pragma once
// The window of the plugin: where the feel comes from, how much of it, and which tracks get it. The
// notes change while it is open, to be heard; they come back when it is closed without a yes
#include "Feel.h"

#include <QObject>
#include <QVariantList>
#include <map>
#include <set>

namespace halfstar {

class FeelBoard : public QObject {
    Q_OBJECT
    Q_PROPERTY(QStringList sources READ sources NOTIFY changed)
    Q_PROPERTY(int source READ source WRITE setSource NOTIFY changed)
    Q_PROPERTY(bool mine READ mine NOTIFY changed)              // one that was kept: it can be deleted
    Q_PROPERTY(bool heard READ heard NOTIFY changed)            // taken from the song: it can be kept
    Q_PROPERTY(QVariantList steps READ steps NOTIFY changed)    // [{ late: -1..1 of half a step, loud }]
    Q_PROPERTY(QVariantList tracks READ tracks NOTIFY changed)  // [{ id, name, color, on }]
    Q_PROPERTY(double timing READ timing WRITE setTiming NOTIFY changed)
    Q_PROPERTY(double accents READ accents WRITE setAccents NOTIFY changed)
public:
    explicit FeelBoard(QString file, QObject* parent = nullptr);

    QStringList sources() const;
    int source() const { return m_source; }
    void setSource(int i);
    bool mine() const { return at() && at()->kind == Kind::Mine; }
    bool heard() const { return at() && at()->kind == Kind::Song; }
    QVariantList steps() const;
    QVariantList tracks() const;
    double timing() const { return m_timing; }
    void setTiming(double t);
    double accents() const { return m_accents; }
    void setAccents(double a);

    void start();                       // on the loop section
    void startFromClip();               // with the feel of the picked clip
    Q_INVOKABLE void toggleTrack(int track);
    Q_INVOKABLE void keep(const QString& name);
    Q_INVOKABLE void forget();
    Q_INVOKABLE void accept();
    Q_INVOKABLE void cancel();

signals:
    void changed();
    void openRequested();
    void closeRequested();

private:
    enum class Kind { Known, Mine, Song };
    struct Source { Kind kind; feel::Feel feel; };
    struct Target { int track; QString name; QColor color; bool on; };
    const Source* at() const { return m_source >= 0 && m_source < int(m_sources.size()) ? &m_sources[size_t(m_source)] : nullptr; }
    bool read(int clip);
    void hear();                        // the notes as they were, with the feel on the chosen tracks
    void putBack();

    QString m_file;
    std::vector<Source> m_sources;
    std::vector<Target> m_targets;
    std::map<int, std::pair<Pattern, int>> m_before;    // by id: as it was, and where it begins in the song
    std::map<int, std::set<int>> m_patterns;            // of each track
    int m_source = 0;
    double m_timing = 1, m_accents = 0.5;
    bool m_open = false;
};

} // namespace halfstar
