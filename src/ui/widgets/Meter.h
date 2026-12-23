#pragma once
#include <QElapsedTimer>
#include <QTimer>
#include <QWidget>
#include <functional>

namespace halfstar {

// What makes the interface move. tick: sixty times a second on every computer, for what falls or is
// counted (meters); frame: once for each image of the screen, 60, 100 or 240 a second, for what
// glides (playheads, knobs that follow an automation). Both are slow while every window is reduced
class UiClock : public QObject {
    Q_OBJECT
public:
    static UiClock& instance();
    // An image of the main window was shown: the next one is prepared at once, in step with the screen
    void shown();
    double rate() const { return m_rate; }      // images a second of the fastest screen in use
signals:
    void tick();
    void frame();
private:
    UiClock();
    void look();        // screens and windows
    void beat();
    QTimer* m_timer;
    QElapsedTimer m_last, m_seen;
    double m_rate = 60, m_due = 0;
    bool m_idle = false;
};

// Stereo peak meter (dB), vertical or horizontal
class Meter : public QWidget {
    Q_OBJECT
public:
    explicit Meter(QWidget* parent = nullptr, Qt::Orientation o = Qt::Vertical);
    // Level source: returns the linear peak of channel 0/1
    void setSource(std::function<float(int)> src) { m_src = std::move(src); }
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent*) override;

private:
    std::function<float(int)> m_src;
    Qt::Orientation m_orient;
    float m_level[2] = { 0, 0 };
    float m_hold[2] = { 0, 0 };
    int m_holdAge[2] = { 0, 0 };
};

} // namespace halfstar
