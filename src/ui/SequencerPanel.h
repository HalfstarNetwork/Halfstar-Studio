#pragma once
#include <QWidget>

class QComboBox;
class QLineEdit;
class QScrollArea;
class QVBoxLayout;

namespace halfstar {

class Knob;

// Step sequencer: one row per instrument, 16 to 128 steps.
// Left click: toggle · Right click: roll (x2, x3, x4…) · Wheel: velocity
class StepRow : public QWidget {
    Q_OBJECT
public:
    StepRow(int channelId, QWidget* parent = nullptr);
    QSize sizeHint() const override;
    static int defaultKey(int channelId);
protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void wheelEvent(QWheelEvent*) override;
private:
    int stepAt(int x) const;
    void setStep(int step, bool on);
    int m_channel;
    int m_paintState = -1; // -1: not dragging, 0/1: state being painted
    bool m_changed = false;
};

class SequencerPanel : public QWidget {
    Q_OBJECT
public:
    explicit SequencerPanel(QWidget* parent = nullptr);
    void rebuild();
    void refreshHeader();

protected:
    void dragEnterEvent(QDragEnterEvent*) override;
    void dropEvent(QDropEvent*) override;

private:
    QWidget* makeRow(int channelId);
    QLineEdit* m_name;
    QComboBox* m_length;
    Knob* m_swing;
    QScrollArea* m_scroll;
    QWidget* m_rows;
    QVBoxLayout* m_rowsLayout;
};

} // namespace halfstar
