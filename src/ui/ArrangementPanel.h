#pragma once
#include "core/Project.h"
#include <QWidget>

class QButtonGroup;
class QComboBox;
class QListWidget;
class QScrollArea;

namespace halfstar {

class ArrangementPanel;

// Vue de l'arrangement : pistes, règle, clips de patterns / audio / automation
class ArrangementCanvas : public QWidget {
    Q_OBJECT
public:
    explicit ArrangementCanvas(ArrangementPanel* panel);
    QSize sizeHint() const override;
    int selectedClip() const { return m_selected; }

    static constexpr int HEADER_W = 150;
    static constexpr int RULER_H = 26;
    static constexpr int LANE_H = 58;
    double pxPerTick = 0.12;
    int scrollX = 0, scrollY = 0;

    double xOf(double tick) const { return HEADER_W + tick * pxPerTick; }
    double tickAt(double x) const { return (x - HEADER_W) / pxPerTick; }
    int laneAt(double y) const { return int((y - RULER_H) / LANE_H); }
    double yOf(int lane) const { return RULER_H + lane * LANE_H; }

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void mouseDoubleClickEvent(QMouseEvent*) override;
    void contextMenuEvent(QContextMenuEvent*) override;
    void dragEnterEvent(QDragEnterEvent*) override;
    void dragMoveEvent(QDragMoveEvent*) override;
    void dropEvent(QDropEvent*) override;
    void keyPressEvent(QKeyEvent*) override;

private:
    enum class Drag { None, Move, Resize, Seek, AutoPoint };
    int clipAt(const QPointF& p, bool* nearRight = nullptr) const;
    QRectF clipRect(const Clip& c) const;
    int sourceLengthTicks(const Clip& c) const;
    void drawClip(QPainter& p, const Clip& c, bool selected);
    void splitClip(int clipId, int tick);
    ArrangementPanel* m_panel;
    Drag m_drag = Drag::None;
    int m_dragClip = -1;
    int m_dragPoint = -1;
    int m_selected = -1;
    QPointF m_pressPos;
    Clip m_orig;
    bool m_changed = false;
};

class ArrangementPanel : public QWidget {
    Q_OBJECT
public:
    explicit ArrangementPanel(QWidget* parent = nullptr);
    enum class Tool { Pencil, Scissors, Eraser };
    Tool tool() const;
    int snapTicks() const;
    int snap(double tick) const;
    void rebuildPatternList();

private:
    ArrangementCanvas* m_canvas;
    QScrollArea* m_scroll;
    QListWidget* m_patterns;
    QComboBox* m_snap;
    QButtonGroup* m_tools;
};

} // namespace halfstar
