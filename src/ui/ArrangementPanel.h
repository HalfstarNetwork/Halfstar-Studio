#pragma once
// Arrangement: one lane per track (with its automation lanes below), clips on
// the timeline, the ruler with the playhead and the loop section.
#include "core/Project.h"
#include <QWidget>
#include <vector>

class QButtonGroup;
class QComboBox;
class QScrollArea;
class QToolButton;

namespace halfstar {

class ArrangementPanel;

class ArrangementCanvas : public QWidget {
    Q_OBJECT
public:
    explicit ArrangementCanvas(ArrangementPanel* panel);
    QSize sizeHint() const override;

    static constexpr int HEADER_W = 190;
    static constexpr int RULER_H = 28;
    static constexpr int LANE_H = 54;
    static constexpr int AUTO_H = 40;
    double pxPerTick = 0.12;
    int scrollX = 0, scrollY = 0;

    double xOf(double tick) const { return HEADER_W + tick * pxPerTick; }
    double tickAt(double x) const { return (x - HEADER_W) / pxPerTick; }

    struct Row { int track; QString param; double y; int h; };
    void rebuildRows();
    const std::vector<Row>& rows() const { return m_rows; }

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
    enum class Drag { None, Move, Resize, Seek, Loop, AutoPoint };
    int rowAt(double y) const;
    int rowOfClip(const Clip& c) const;
    int clipAt(const QPointF& p, bool* nearRight = nullptr) const;
    QRectF clipRect(const Clip& c) const;
    int sourceLengthTicks(const Clip& c) const;
    void drawClip(QPainter& p, const Clip& c, bool selected);
    void drawHeader(QPainter& p, const Row& row, double x);
    void splitClip(int clipId, int tick);
    void duplicateSelected(bool linked);
    void deleteSelected();
    void addAutomationLane(int trackId, const QPoint& globalPos);
    ArrangementPanel* m_panel;
    std::vector<Row> m_rows;
    Drag m_drag = Drag::None;
    int m_dragClip = -1;
    int m_dragPoint = -1;
    QPointF m_pressPos;
    Clip m_orig;
    int m_loopAnchor = 0;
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

protected:
    void resizeEvent(QResizeEvent* e) override;

private:
    ArrangementCanvas* m_canvas;
    QScrollArea* m_scroll;
    QComboBox* m_snap;
    QButtonGroup* m_tools;
    QToolButton* m_loop;
};

} // namespace halfstar
