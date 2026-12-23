#pragma once
// Base of the custom-painted editors (sequencer grid, arrangement, piano roll)
// in Qt Quick. The editor paints a large "content" area through a viewport the
// size of the item: scrollX / scrollY say which part is shown, and every mouse
// event arrives in content coordinates, like a QWidget inside a QScrollArea.
#include "ui/Theme.h"

#include <QTimer>
#include <optional>
#include <QFontMetrics>
#include <QMouseEvent>
#include "CrispItem.h"
#include "ui/Cursors.h"

namespace halfstar {

class CanvasItem : public CrispItem {
    Q_OBJECT
    Q_PROPERTY(qreal contentWidth READ contentWidth NOTIFY contentSizeChanged)
    Q_PROPERTY(qreal contentHeight READ contentHeight NOTIFY contentSizeChanged)
    Q_PROPERTY(qreal scrollX READ scrollXF WRITE setScrollX NOTIFY scrollChanged)
    Q_PROPERTY(qreal scrollY READ scrollYF WRITE setScrollY NOTIFY scrollChanged)
    // Zoom sliders: 0..1 between the smallest and the largest size (-1: no zoom that way)
    Q_PROPERTY(qreal zoomX READ zoomX WRITE setZoomX NOTIFY zoomChanged)
    Q_PROPERTY(qreal zoomY READ zoomY WRITE setZoomY NOTIFY zoomChanged)
    // Playhead in the view, drawn over the editor by Playhead.qml: playing does not repaint it all
    Q_PROPERTY(qreal playheadX READ playheadX NOTIFY playheadMoved)
    Q_PROPERTY(int leftMargin READ leftMargin CONSTANT)
    Q_PROPERTY(int topMargin READ topMargin NOTIFY contentSizeChanged)
public:
    explicit CanvasItem(QQuickItem* parent = nullptr);

    int scrollX = 0, scrollY = 0;
    qreal scrollXF() const { return scrollX; }
    qreal scrollYF() const { return scrollY; }
    void setScrollX(qreal v);
    void setScrollY(qreal v);
    Q_INVOKABLE void scrollBy(qreal dx, qreal dy) { setScrollX(scrollX + dx); setScrollY(scrollY + dy); }

    // Size of the whole content; the viewport is the item itself
    virtual QSize contentSize() const = 0;
    qreal contentWidth() const { return std::max<qreal>(contentSize().width(), width()); }
    qreal contentHeight() const { return std::max<qreal>(contentSize().height(), height()); }
    // Content size in the QWidget sense (what width()/height() meant for a widget in a scroll area)
    int cw() const { return int(contentWidth()); }
    int ch() const { return int(contentHeight()); }
    QRect rect() const { return QRect(0, 0, cw(), ch()); }
    QRect visibleRect() const { return QRect(scrollX, scrollY, int(width()) + 1, int(height()) + 1); }
    void contentChanged();   // call when contentSize() changed

    qreal zoomX() const { return zoomPosition(Qt::Horizontal); }
    qreal zoomY() const { return zoomPosition(Qt::Vertical); }
    void setZoomX(qreal v) { setZoomPosition(Qt::Horizontal, v); }
    void setZoomY(qreal v) { setZoomPosition(Qt::Vertical, v); }
    // Zooms by a factor, keeping what is at viewPos (in the view) in place
    void zoomBy(Qt::Orientation o, double factor, qreal viewPos);
    Q_INVOKABLE virtual void zoomToFit() {}
    qreal playheadX() const { return m_playheadX; }
    // Headers pinned to the left and to the top
    virtual int leftMargin() const { return 0; }
    virtual int topMargin() const { return 0; }

    static QFont font() { return Theme::uiFont(); }
    static QFontMetrics fontMetrics() { return QFontMetrics(font()); }

    void paint(QPainter* p) override;

signals:
    void contentSizeChanged();
    void scrollChanged();
    void zoomChanged();
    void playheadMoved();

protected:
    // Implemented by the editors (content coordinates)
    virtual void paintCanvas(QPainter& p, const QRect& vis) = 0;
    virtual void canvasPress(QMouseEvent*) {}
    virtual void canvasMove(QMouseEvent*) {}       // also called while hovering (no button)
    virtual void canvasRelease(QMouseEvent*) {}
    virtual void canvasDoubleClick(QMouseEvent*) {}
    // Ways the view follows what is being dragged when the mouse goes past its edge
    virtual Qt::Orientations dragScrolls() const { return {}; }
    virtual void canvasContextMenu(const QPoint& contentPos, const QPoint& globalPos) { Q_UNUSED(contentPos); Q_UNUSED(globalPos); }
    // Return true when handled; the default scrolls
    virtual bool canvasWheel(QWheelEvent*) { return false; }
    virtual void canvasHoverLeave() {}
    // The mouse pointer there: what pressing would do, or what is being done. None: left as it is
    virtual std::optional<cursors::Kind> cursorAt(const QPointF&, Qt::KeyboardModifiers) const { return {}; }
    // Hint for what is under the mouse, and the part it is about (content coordinates)
    virtual QString canvasHint(const QPointF&, QRectF*) const { return {}; }
    // Size of one unit (tick, key, track...), changed by the zoom; nullptr = no zoom that way
    virtual double* zoomValue(Qt::Orientation) { return nullptr; }
    virtual std::pair<double, double> zoomRange(Qt::Orientation) const { return { 1, 1 }; }
    virtual double zoomDefault(Qt::Orientation) const { return 1; }
    virtual void zoomed(Qt::Orientation) {}      // sizes changed: rebuild what depends on them
    // Content x of the playhead, negative when it is not shown
    virtual double playheadContentX() const { return -1; }
    void updatePlayhead();
    bool event(QEvent* e) override;

    void mousePressEvent(QMouseEvent* e) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void mouseReleaseEvent(QMouseEvent* e) override;
    void mouseUngrabEvent() override;
    void mouseDoubleClickEvent(QMouseEvent* e) override;
    void hoverMoveEvent(QHoverEvent* e) override;
    void hoverLeaveEvent(QHoverEvent* e) override;
    void wheelEvent(QWheelEvent* e) override;
    void geometryChange(const QRectF& n, const QRectF& o) override;

private:
    void point(const QPointF& pos, Qt::KeyboardModifiers mods);
    bool eventFilter(QObject* o, QEvent* e) override;
    QPointF m_hover;                        // where the mouse is, while it is over the view
    bool m_watchesKeys = false;
    int m_cursor = -1;                      // cursors::Kind, -1: none was given
    qreal zoomPosition(Qt::Orientation o) const;
    void setZoomPosition(Qt::Orientation o, qreal v);
    qreal m_playheadX = -1;
    QMouseEvent translated(QMouseEvent* e) const;
    // The last move of a drag, played again while the view scrolls under it
    struct Held { bool on = false; QPointF pos, global; Qt::MouseButtons buttons; Qt::KeyboardModifiers modifiers; } m_held;
    QTimer m_edge;
    QPointF pastEdge() const;
    void scrollAtEdge();
};

} // namespace halfstar
