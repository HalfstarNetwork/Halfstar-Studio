#pragma once
#include <QWidget>
#include <functional>

namespace halfstar {

// Shared UI refresh clock (~60 fps, ten times slower while every window is reduced)
class UiClock : public QObject {
    Q_OBJECT
public:
    static UiClock& instance();
signals:
    void tick();
private:
    UiClock();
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
