#pragma once
// Channel fader drawn like a console fader: dB scale, slot, cap, and an
// optional stereo peak meter next to it sharing the same scale.
#include <QWidget>
#include <functional>

namespace halfstar {

class Fader : public QWidget {
    Q_OBJECT
public:
    explicit Fader(QWidget* parent = nullptr);

    // Linear gain, 0 .. 1.4125 (1 = 0 dB, top = +3 dB)
    void setGain(float g);
    float gain() const { return m_gain; }
    void setDefaultGain(float g) { m_default = g; }
    void setMeterSource(std::function<float(int)> src) { m_src = std::move(src); }

    static float gainToPos(float g);
    static float posToGain(float p);
    static QString gainText(float g);

    QSize sizeHint() const override { return { 56, 220 }; }
    QSize minimumSizeHint() const override { return { 48, 120 }; }

signals:
    void gainChanged(float g);
    void editingFinished();

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void mouseDoubleClickEvent(QMouseEvent*) override;
    void wheelEvent(QWheelEvent*) override;

private:
    QRect travel() const;
    int yForPos(float p) const;
    float posForY(int y) const;
    float meterPos(float peak) const;

    float m_gain = 1.f;
    float m_default = 1.f;
    bool m_drag = false;
    int m_grabOffset = 0;
    int m_lastY = 0;
    std::function<float(int)> m_src;
    float m_level[2] = { 0, 0 };
    float m_hold[2] = { 0, 0 };
    int m_holdAge[2] = { 0, 0 };
};

} // namespace halfstar
