#pragma once
// Settings moved by hand. When writing is on, what is done while the song plays becomes
// automation: the hand has the priority over the curve that is there, which is replaced only
// where the hand was.
#include "Project.h"

#include <QObject>
#include <QTimer>
#include <map>

namespace halfstar {

class Gestures : public QObject {
    Q_OBJECT
public:
    static Gestures& instance();

    bool writing() const { return m_writing; }
    void setWriting(bool on);

    // Every knob, fader and controller sets its value here (main thread). held: release() will be
    // called; if not, the gesture ends when nothing moved for a moment
    // The volume and the pan of a track take those of the tracks picked with it along (App::tracksWith),
    // unless alone: a controller that has a fader for each of them
    void set(const QString& paramId, float value, bool held, bool alone = false);
    void release(const QString& paramId);

    // The song stops or jumps: writes what is being done
    void finishAll();

signals:
    void writingChanged();
    void moved(const QString& paramId);     // along with another one

private:
    Gestures();
    struct Gesture {
        std::vector<AutoPoint> points;      // ticks of the song
        float before = 0.f;                 // where the setting rests
        std::vector<std::pair<QString, float>> others;      // settings that go with it, and where they rest
        bool held = false;
        qint64 last = 0;                    // ms, of the last move
    };
    void follow();                          // a timer while something is being written
    void write(const QString& paramId, Gesture& g);
    void wrap(const QString& paramId, Gesture& g);
    void setOne(const QString& paramId, float value, bool held);
    void releaseOne(const QString& paramId);
    // What goes along with the setting that is moved, and where it all began
    struct {
        QString lead;
        float from = 0;
        std::vector<std::pair<QString, float>> others;
        bool held = false;
        qint64 last = 0;
    } m_along;
    void gather(const QString& paramId);
    std::map<QString, Gesture> m_gestures;
    bool m_writing = false;
    QTimer m_timer;
};

namespace automation {
// Points that are not needed to draw the same line (tolerance: a part of the range)
void simplify(std::vector<AutoPoint>& points, float tolerance);
// Writes points (ticks of the song, at least two) in the automation of a parameter, in place of
// what was there between the first and the last. before: the value outside, when there was nothing
void write(Project& p, const QString& paramId, const std::vector<AutoPoint>& points, float before);
} // namespace automation

} // namespace halfstar
