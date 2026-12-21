#pragma once
// Arrangement (Qt Quick): one lane per track with its automation lanes below,
// clips on the timeline, the ruler with the playhead and the loop section.
// Track headers are pinned on the left, the ruler at the top.
#include "CanvasItem.h"
#include "TrackReorder.h"
#include "core/Project.h"

#include <functional>
#include <vector>

class QMenu;

namespace halfstar {

struct ArrangementStyle;

class ArrangementView : public CanvasItem {
    Q_OBJECT
    Q_PROPERTY(int tool READ toolIndex WRITE setTool NOTIFY toolChanged)
    Q_PROPERTY(int snapTicks READ snapTicks WRITE setSnapTicks NOTIFY snapChanged)
    Q_PROPERTY(bool looping READ looping WRITE setLooping NOTIFY loopingChanged)
public:
    explicit ArrangementView(QQuickItem* parent = nullptr);
    QSize contentSize() const override;

    static constexpr int HEADER_W = 210;
    static constexpr int SECTION_H = 18;    // song sections, at the top of the ruler
    static constexpr int RULER_H = SECTION_H + 28;
    static constexpr int LANE_H = 46;
    static constexpr int AUTO_H = 42;
    double pxPerTick = 0.12;

    double xOf(double tick) const { return HEADER_W + tick * pxPerTick; }
    double tickAt(double x) const { return (x - HEADER_W) / pxPerTick; }

    struct Row { int track; QString param; double y; int h; };
    void rebuildRows();

    enum class Tool { Pencil, Scissors, Eraser };
    int toolIndex() const { return int(m_tool); }
    void setTool(int t);
    int snapTicks() const { return m_snap; }
    void setSnapTicks(int s);
    int snap(double tick) const;
    bool looping() const { return m_looping; }
    void setLooping(bool on);

    Q_INVOKABLE void zoom(double factor);
    Q_INVOKABLE void dropFiles(const QStringList& urls, qreal viewX, qreal viewY);
    // Browser drag and drop: sounds become clips on audio tracks (or a new audio track),
    // replace the sound of an instrument track; instruments replace / create an instrument track
    Q_INVOKABLE void dragHover(qreal viewX, qreal viewY, bool active);
    Q_INVOKABLE void dropItems(const QStringList& items, qreal viewX, qreal viewY);

    // Song sections (Intro, Verse, Drop...) and whole-song edits of the loop section
    Q_INVOKABLE void showSectionMenu();
    Q_INVOKABLE void addSection(int tick, const QString& name);
    Q_INVOKABLE void duplicateSection();

signals:
    void toolChanged();
    void snapChanged();
    void loopingChanged();

protected:
    void paintCanvas(QPainter& p, const QRect& vis) override;
    void canvasPress(QMouseEvent*) override;
    void canvasMove(QMouseEvent*) override;
    void canvasRelease(QMouseEvent*) override;
    void canvasDoubleClick(QMouseEvent*) override;
    void canvasHoverLeave() override { if (m_hoverAdd) { m_hoverAdd = false; update(); } }
    void canvasContextMenu(const QPoint& contentPos, const QPoint& globalPos) override;
    void zoomAround(double factor, qreal viewX) override;
    void keyPressEvent(QKeyEvent*) override;

private:
    enum class Drag { None, Move, Resize, Seek, Loop, AutoPoint };
    void syncLooping();
    int rowAt(double y) const;
    int rowOfClip(const Clip& c) const;
    int clipAt(const QPointF& p, bool* nearRight = nullptr) const;
    QRectF clipRect(const Clip& c) const;
    int sourceLengthTicks(const Clip& c) const;
    void drawClip(QPainter& p, const ArrangementStyle& style, const Clip& c, bool selected, const QRect& vis);
    QRectF toggleRect(const Row& row, int which, double x) const { return QRectF(x + HEADER_W - 49 + which * 21, row.y + (row.h - 18) / 2.0, 19, 17); } // 0 = mute, 1 = solo
    void drawSections(QPainter& p, const QRect& vis);
    void sectionContextMenu(int tick, const QPoint& globalPos);
    void fillSectionNames(QMenu* menu, const std::function<void(const QString&)>& pick);
    void editTime(const QString& label, const std::function<void(Project&)>& fn);
    void drawHeader(QPainter& p, const ArrangementStyle& style, const Row& row, double x);
    void splitClip(int clipId, int tick);
    void duplicateSelected(bool linked);
    void deleteSelected();
    void addAutomationLane(int trackId, const QPoint& globalPos);
    std::vector<Row> m_rows;
    std::vector<TrackReorder::Slot> trackPlaces() const;
    TrackReorder m_reorder;
    int m_dropRow = -1;         // row index, -2 = new track, -1 = none
    bool m_hoverAdd = false;
    static constexpr int ADD_H = 36;
    double rowsBottom() const { return m_rows.empty() ? RULER_H : m_rows.back().y + m_rows.back().h; }
    Tool m_tool = Tool::Pencil;
    int m_snap = TICKS_PER_BAR;
    bool m_looping = false;
    Drag m_drag = Drag::None;
    int m_dragClip = -1;
    int m_dragPoint = -1;
    QPointF m_pressPos;
    Clip m_orig;
    int m_loopAnchor = 0;
    bool m_changed = false;
};

} // namespace halfstar
