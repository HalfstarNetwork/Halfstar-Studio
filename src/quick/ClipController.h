#pragma once
// QML singleton "Clips": the settings of the picked clips, shown under the arrangement
#include "audio/Sample.h"
#include "core/Project.h"

#include <QColor>
#include <QObject>
#include <QStringList>
#include <functional>
#include <vector>

namespace halfstar {

class ClipController : public QObject {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY changed)
    Q_PROPERTY(QString type READ type NOTIFY changed)            // "notes", "audio", "automation", "" when mixed
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY changed)
    Q_PROPERTY(QString place READ place NOTIFY changed)          // "Bars 5 – 8"
    Q_PROPERTY(QColor color READ color NOTIFY changed)
    Q_PROPERTY(bool muted READ muted WRITE setMuted NOTIFY changed)
    Q_PROPERTY(int transpose READ transpose NOTIFY changed)
    Q_PROPERTY(qreal gain READ gain NOTIFY changed)              // dB
    Q_PROPERTY(qreal pitch READ pitch NOTIFY changed)
    Q_PROPERTY(qreal fadeIn READ fadeIn NOTIFY changed)          // beats
    Q_PROPERTY(qreal fadeOut READ fadeOut NOTIFY changed)
    Q_PROPERTY(bool tempoSync READ tempoSync WRITE setTempoSync NOTIFY changed)
    Q_PROPERTY(int takes READ takes NOTIFY changed)              // recorded over a loop: how many
    Q_PROPERTY(int take READ take WRITE setTake NOTIFY changed)  // 0 = the first
    Q_PROPERTY(qreal tempo READ tempo NOTIFY changed)            // of the loop, when it follows the project
    Q_PROPERTY(bool volumeLine READ volumeLine WRITE setVolumeLine NOTIFY changed)      // drawn on audio clips
    Q_PROPERTY(bool linked READ linked NOTIFY changed)
    Q_PROPERTY(QStringList palette READ palette CONSTANT)
public:
    explicit ClipController(QObject* parent = nullptr);
    int count() const;
    QString type() const;
    QString name() const;
    void setName(const QString& n);
    QString place() const;
    QColor color() const;
    bool muted() const;
    void setMuted(bool on);
    int transpose() const;
    qreal gain() const;
    qreal pitch() const;
    qreal fadeIn() const;
    qreal fadeOut() const;
    bool tempoSync() const;
    void setTempoSync(bool on);
    int takes() const;
    int take() const;
    void setTake(int take);
    qreal tempo() const;
    bool linked() const;
    bool volumeLine() const;
    void setVolumeLine(bool on);
    QStringList palette() const;

    // key: transpose, gain, pitch, fadeIn, fadeOut, tempo. commit: the user let go of the control
    Q_INVOKABLE void set(const QString& key, qreal value, bool commit);
    Q_INVOKABLE void setColor(const QString& color);   // "" = the colour of the track
    Q_INVOKABLE void makeUnique();
    // The sound of audio clips
    Q_INVOKABLE void findTempo();
    Q_INVOKABLE void useTempoForProject();
    // The song goes with someone who played without a metronome (core/Beats.h). Then, when it was
    // counted in another way: "later" (the bars begin one beat later),
    // "off" (half a beat), "half" (as fast), "twice"
    Q_INVOKABLE void songFollows(const QString& change = {});
    Q_INVOKABLE void tuneToProject();                  // to the key of the project
    Q_INVOKABLE void useKeyForProject();
    Q_INVOKABLE void reverse();
    // What was played a little early or late goes to the grid. ticks: 0 as it was recorded
    Q_INVOKABLE void tighten(int ticks, double strength);
    // Another voice gives the timing: the tracks that are heard at the same time, [{ track, name }]
    Q_INVOKABLE QVariantList guides() const;
    Q_INVOKABLE void follow(int track);
    Q_INVOKABLE void normalize();                      // with the gain of the clip
    Q_INVOKABLE void sliceToSampler();
    // Cut and put together (core/AudioCuts.h). Several clips, also of several tracks
    Q_INVOKABLE static void removeSilences();
    Q_INVOKABLE static void crossfade();
    Q_INVOKABLE static void join();
    Q_INVOKABLE void open();                           // in the piano roll

signals:
    void changed();

private:
    // The picked audio clips with their sounds, read outside the lock of the project
    struct Heard { Clip clip; SamplePtr sound; };
    static std::vector<Heard> heard();
    void edit(const QString& label, bool commit, bool structural, const std::function<void(Clip&)>& fn);
    template <class T> T read(T none, const std::function<T(const Clip&)>& fn) const;
};

} // namespace halfstar
