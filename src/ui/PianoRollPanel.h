#pragma once
#include "core/Project.h"
#include <QWidget>
#include <functional>
#include <set>

class QCheckBox;
class QComboBox;
class QLabel;
class QScrollArea;

namespace halfstar {

class PianoRollPanel;

// Note area (with the keyboard pinned to the left)
class PianoRollCanvas : public QWidget {
    Q_OBJECT
public:
    explicit PianoRollCanvas(PianoRollPanel* panel);
    QSize sizeHint() const override;
    static constexpr int KEY_H = 14;
    static constexpr int KEYS_W = 58;
    double pxPerTick = 0.5;
    int scrollX = 0;            // set by the panel (sticky keyboard)
    std::set<int> selection;    // indices into the channel's note list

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
    void enterEvent(QEnterEvent*) override;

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
    int chordMode() const;
    // Runs fn on the selected notes (or all notes when nothing is selected)
    void editNotes(const QString& label, const std::function<void(std::vector<Note>&)>& fn);
    void importNotes(int formatIndex);
    void exportNotes(int formatIndex);
    void ensureVisibleKey(int key);
    void refreshHeader();

protected:
    bool eventFilter(QObject* o, QEvent* e) override;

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
    QComboBox* m_chord;
    QWidget* m_empty = nullptr;
    friend class PianoRollCanvas;
};

} // namespace halfstar
