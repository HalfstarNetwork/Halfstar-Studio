#pragma once
// The guided tour: the first song, one thing to do at a time. A step is over when it was really done,
// whatever the way; nothing is ever done for the user, or out of reach. What each step says is in
// GuideCard.qml.
#include <QObject>
#include <QString>
#include <QTimer>

namespace halfstar {

class Studio;

class GuideController : public QObject {
    Q_OBJECT
    Q_PROPERTY(int step READ step NOTIFY changed)
    Q_PROPERTY(int steps READ steps CONSTANT)               // things to do, without the first and the last cards
    Q_PROPERTY(bool succeeded READ succeeded NOTIFY changed)    // this step was just done
    Q_PROPERTY(bool ready READ ready NOTIFY changed)        // the project has something to play with
    Q_PROPERTY(QString target READ target NOTIFY changed)   // what to look at: "play", or the key of a tab
public:
    enum Step { Off = -1, Offer, Listen, Beat, Melody, Longer, Mix, Export, End };
    explicit GuideController(Studio* studio);

    int step() const { return m_step; }
    int steps() const { return End - Listen; }
    bool succeeded() const { return m_succeeded; }
    bool ready() const;
    QString target() const;
    Q_INVOKABLE void start();       // in the project that is open; asks for a template when it is empty
    Q_INVOKABLE void next();
    Q_INVOKABLE void close();       // it does not come back by itself
    Q_INVOKABLE void showMe();      // opens the tab of this step

signals:
    void changed();

private:
    struct State { size_t notes = 0; int clips = 0; size_t volumes = 0; };
    State state() const;
    void go(int step);
    void check();
    void succeed();
    Studio* m_studio;
    State m_before;
    int m_step = Off;
    bool m_succeeded = false, m_waiting = false;    // waiting: for a project to begin with
    QTimer m_pause;
};

} // namespace halfstar
