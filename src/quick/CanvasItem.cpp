#include "CanvasItem.h"

#include <QPainter>
#include <QNativeGestureEvent>
#include <QWheelEvent>
#include <cmath>

namespace halfstar {

CanvasItem::CanvasItem(QQuickItem* parent) : QQuickPaintedItem(parent) {
    setAcceptedMouseButtons(Qt::AllButtons);
    setAcceptHoverEvents(true);
    setAntialiasing(true);
    setFlag(ItemIsFocusScope, false);
    setActiveFocusOnTab(true);
    connect(&Theme::instance(), &Theme::changed, this, [this] { update(); });
}

void CanvasItem::setScrollX(qreal v) {
    const int nv = int(std::clamp(v, 0.0, std::max(0.0, contentWidth() - width())));
    if (nv == scrollX) return;
    scrollX = nv;
    update();
    emit scrollChanged();
}

void CanvasItem::setScrollY(qreal v) {
    const int nv = int(std::clamp(v, 0.0, std::max(0.0, contentHeight() - height())));
    if (nv == scrollY) return;
    scrollY = nv;
    update();
    emit scrollChanged();
}

void CanvasItem::contentChanged() {
    emit contentSizeChanged();
    setScrollX(scrollX);
    setScrollY(scrollY);
    update();
}

void CanvasItem::geometryChange(const QRectF& n, const QRectF& o) {
    QQuickPaintedItem::geometryChange(n, o);
    if (n.size() != o.size()) contentChanged();
}

void CanvasItem::paint(QPainter* p) {
    p->save();
    p->translate(-scrollX, -scrollY);
    paintCanvas(*p, visibleRect());
    p->restore();
}

QMouseEvent CanvasItem::translated(QMouseEvent* e) const {
    const QPointF pos = e->position() + QPointF(scrollX, scrollY);
    return QMouseEvent(e->type(), pos, e->scenePosition(), e->globalPosition(), e->button(), e->buttons(), e->modifiers(),
                       e->pointingDevice());
}

void CanvasItem::mousePressEvent(QMouseEvent* e) {
    forceActiveFocus(Qt::MouseFocusReason);
    QMouseEvent t = translated(e);
    canvasPress(&t);
    // the right button also opens the editor's context menu, if it has one
    if (e->button() == Qt::RightButton) canvasContextMenu(t.position().toPoint(), e->globalPosition().toPoint());
    e->accept();
}
void CanvasItem::mouseMoveEvent(QMouseEvent* e) { QMouseEvent t = translated(e); canvasMove(&t); }
void CanvasItem::mouseReleaseEvent(QMouseEvent* e) { QMouseEvent t = translated(e); canvasRelease(&t); }
void CanvasItem::mouseDoubleClickEvent(QMouseEvent* e) { QMouseEvent t = translated(e); canvasDoubleClick(&t); }

void CanvasItem::hoverMoveEvent(QHoverEvent* e) {
    const QPointF pos = e->position() + QPointF(scrollX, scrollY);
    QMouseEvent t(QEvent::MouseMove, pos, pos, mapToGlobal(e->position()), Qt::NoButton, Qt::NoButton, e->modifiers());
    canvasMove(&t);
}
void CanvasItem::hoverLeaveEvent(QHoverEvent*) { canvasHoverLeave(); }

void CanvasItem::wheelEvent(QWheelEvent* e) {
    if (canvasWheel(e)) { e->accept(); return; }
    // Ctrl + wheel, and the pinch of Windows precision touchpads (sent as Ctrl + wheel): zoom
    if (e->modifiers() & Qt::ControlModifier) {
        const double steps = e->angleDelta().y() / 120.0;
        zoomAround(std::pow(1.15, steps), e->position().x());
        e->accept();
        return;
    }
    if (!e->pixelDelta().isNull() || e->phase() != Qt::NoScrollPhase) {
        // Trackpad: two-finger scroll moves freely in both directions
        const QPoint d = e->pixelDelta().isNull() ? e->angleDelta() / 4 : e->pixelDelta();
        setScrollX(scrollX - d.x());
        setScrollY(scrollY - d.y());
    } else {
        // Mouse wheel: vertical, Shift for sideways
        const QPoint d = e->angleDelta() / 2;
        if ((e->modifiers() & Qt::ShiftModifier) || d.x() != 0) setScrollX(scrollX - (d.x() != 0 ? d.x() : d.y()));
        else setScrollY(scrollY - d.y());
    }
    e->accept();
}

bool CanvasItem::event(QEvent* e) {
    if (e->type() == QEvent::NativeGesture) {
        auto* g = static_cast<QNativeGestureEvent*>(e);
        if (g->gestureType() == Qt::ZoomNativeGesture) {           // pinch (macOS, Linux touchpads)
            zoomAround(1.0 + g->value(), g->position().x());
            e->accept();
            return true;
        }
        if (g->gestureType() == Qt::SmartZoomNativeGesture) {      // two-finger double tap: back to a normal zoom
            zoomAround(0, g->position().x());
            e->accept();
            return true;
        }
    }
    return QQuickPaintedItem::event(e);
}

} // namespace halfstar
