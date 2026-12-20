#pragma once
#include <QWidget>

class QComboBox;
class QLineEdit;
class QScrollArea;
class QVBoxLayout;

namespace halfstar {

class Knob;

// Séquenceur pas à pas : une ligne par instrument, 16/32/64 pas.
// Clic gauche : activer/désactiver · Clic droit : roll (x2, x3, x4…) · Molette : vélocité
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
    int m_paintState = -1; // -1 : pas de glisser, 0/1 : état peint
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
