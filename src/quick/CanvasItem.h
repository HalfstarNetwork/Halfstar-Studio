#pragma once
// Base of the custom-painted editors (sequencer grid, arrangement, piano roll)
// in Qt Quick. The editor paints a large "content" area through a viewport the
// size of the item: scrollX / scrollY say which part is shown, and every mouse
// event arrives in content coordinates, like a QWidget inside a QScrollArea.
#include "ui/Theme.h"

#include <QFontMetrics>
#include <QMouseEvent>
#include <QQuickPaintedItem>

namespace halfstar {

class CanvasItem : public QQuickPaintedItem {
    Q_OBJECT
    Q_PROPERTY(qreal contentWidth READ contentWidth NOTIFY contentSizeChanged)
    Q_PROPERTY(qreal contentHeight READ contentHeight NOTIFY contentSizeChanged)
    Q_PROPERTY(qreal scrollX READ scrollXF WRITE setScrollX NOTIFY scrollChanged)
    Q_PROPERTY(qreal scrollY READ scrollYF WRITE setScrollY NOTIFY scrollChanged)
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

    static QFont font() { return Theme::uiFont(); }
    static QFontMetrics fontMetrics() { return QFontMetrics(font()); }

    void paint(QPainter* p) override;

signals:
    void contentSizeChanged();
    void scrollChanged();

protected:
    // Implemented by the editors (content coordinates)
    virtual void paintCanvas(QPainter& p, const QRect& vis) = 0;
    virtual void canvasPress(QMouseEvent*) {}
    virtual void canvasMove(QMouseEvent*) {}       // also called while hovering (no button)
    virtual void canvasRelease(QMouseEvent*) {}
    virtual void canvasDoubleClick(QMouseEvent*) {}
    virtual void canvasContextMenu(const QPoint& contentPos, const QPoint& globalPos) { Q_UNUSED(contentPos); Q_UNUSED(globalPos); }
    // Return true when handled; the default scrolls
    virtual bool canvasWheel(QWheelEvent*) { return false; }
    virtual void canvasHoverLeave() {}
    // Pinch or Ctrl+wheel: zoom by factor around a point of the view (x in item coordinates)
    virtual void zoomAround(double factor, qreal viewX) { Q_UNUSED(factor); Q_UNUSED(viewX); }
    bool event(QEvent* e) override;

    void mousePressEvent(QMouseEvent* e) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void mouseReleaseEvent(QMouseEvent* e) override;
    void mouseDoubleClickEvent(QMouseEvent* e) override;
    void hoverMoveEvent(QHoverEvent* e) override;
    void hoverLeaveEvent(QHoverEvent* e) override;
    void wheelEvent(QWheelEvent* e) override;
    void geometryChange(const QRectF& n, const QRectF& o) override;

private:
    QMouseEvent translated(QMouseEvent* e) const;
};

} // namespace halfstar
