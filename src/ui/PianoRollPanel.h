#pragma once
#include "core/Project.h"
#include <QWidget>
#include <set>

class QCheckBox;
class QComboBox;
class QLabel;
class QScrollArea;

namespace halfstar {

class PianoRollPanel;

// Zone de notes (avec clavier collé à gauche)
class PianoRollCanvas : public QWidget {
    Q_OBJECT
public:
    explicit PianoRollCanvas(PianoRollPanel* panel);
    QSize sizeHint() const override;
    static constexpr int KEY_H = 14;
    static constexpr int KEYS_W = 58;
    double pxPerTick = 0.5;
    int scrollX = 0;            // fourni par le panneau (clavier « collant »)
    std::set<int> selection;    // indices dans la liste des notes du canal

    int tickAt(double x) const { return int((x - KEYS_W) / pxPerTick); }
    int keyAt(double y) const { return 127 - int(y / KEY_H); }
    double xOf(int tick) const { return KEYS_W + tick * pxPerTick; }
    double yOf(int key) const { return (127 - key) * KEY_H; }

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void mouseDoubleClickEvent(QMouseEvent*) override;
    void keyPressEvent(QKeyEvent*) override;

private:
    enum class Drag { None, Move, Resize, Select, Erase, Keyboard };
    int noteAt(const QPointF& p, bool* nearRightEdge = nullptr) const;
    std::vector<Note>* notes();
    void preview(int key, bool on);
    PianoRollPanel* m_panel;
    Drag m_drag = Drag::None;
    QPointF m_pressPos, m_curPos;
    int m_pressTick = 0, m_pressKey = 0;
    std::vector<Note> m_origNotes;
    int m_previewKey = -1;
    bool m_changed = false;
};

class VelocityLane : public QWidget {
    Q_OBJECT
public:
    explicit VelocityLane(PianoRollCanvas* canvas);
protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
private:
    void edit(QPointF p);
    PianoRollCanvas* m_canvas;
    bool m_changed = false;
};

class PianoRollPanel : public QWidget {
    Q_OBJECT
public:
    explicit PianoRollPanel(QWidget* parent = nullptr);
    int snapTicks() const;
    int snap(int tick) const;
    int snapKey(int key) const;
    int lastLength = TICKS_PER_STEP * 2;
    bool slideMode() const;
    void ensureVisibleKey(int key);
    void refreshHeader();

private:
    PianoRollCanvas* m_canvas;
    VelocityLane* m_velocity;
    QScrollArea* m_scroll;
    QLabel* m_channelLabel;
    QComboBox* m_snap;
    QComboBox* m_root;
    QComboBox* m_scale;
    QCheckBox* m_lockScale;
    QCheckBox* m_slide;
    friend class PianoRollCanvas;
};

} // namespace halfstar
