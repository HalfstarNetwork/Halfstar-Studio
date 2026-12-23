#include "CanvasItem.h"
#include "Hints.h"
#include "ui/widgets/Meter.h"

#include <QCoreApplication>
#include <QPainter>
#include <QQuickWindow>
#include <QNativeGestureEvent>
#include <QWheelEvent>
#include <cmath>
#include <utility>

namespace halfstar {

CanvasItem::CanvasItem(QQuickItem* parent) : CrispItem(parent) {
    setAcceptedMouseButtons(Qt::AllButtons);
    setAcceptHoverEvents(true);
    setAntialiasing(true);
    setFlag(ItemIsFocusScope, false);
    setActiveFocusOnTab(true);
    connect(&Theme::instance(), &Theme::changed, this, [this] { update(); });
    connect(&UiClock::instance(), &UiClock::frame, this, [this] { if (isVisible()) updatePlayhead(); });
    connect(this, &CanvasItem::scrollChanged, this, &CanvasItem::updatePlayhead);
    m_edge.setInterval(25);
    connect(&m_edge, &QTimer::timeout, this, &CanvasItem::scrollAtEdge);
    connect(this, &CanvasItem::zoomChanged, this, &CanvasItem::updatePlayhead);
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

qreal CanvasItem::zoomPosition(Qt::Orientation o) const {
    const double* v = const_cast<CanvasItem*>(this)->zoomValue(o);
    if (!v) return -1;
    const auto [lo, hi] = zoomRange(o);
    return std::clamp(std::log(*v / lo) / std::log(hi / lo), 0.0, 1.0);
}

void CanvasItem::setZoomPosition(Qt::Orientation o, qreal v) {
    const double* now = zoomValue(o);
    if (!now) return;
    const auto [lo, hi] = zoomRange(o);
    const bool h = o == Qt::Horizontal;
    zoomBy(o, lo * std::pow(hi / lo, std::clamp(v, 0.0, 1.0)) / *now, h ? leftMargin() + (width() - leftMargin()) / 2 : topMargin() + (height() - topMargin()) / 2);
}

void CanvasItem::zoomBy(Qt::Orientation o, double factor, qreal viewPos) {
    double* v = zoomValue(o);
    if (!v) return;
    const auto [lo, hi] = zoomRange(o);
    const double before = *v, after = std::clamp(factor > 0 ? before * factor : zoomDefault(o), lo, hi);
    if (after == before) return;
    const bool h = o == Qt::Horizontal;
    const double margin = h ? leftMargin() : topMargin();
    const double unit = std::max(0.0, (h ? scrollX : scrollY) + viewPos - margin) / before;
    *v = after;
    zoomed(o);
    contentChanged();
    if (h) setScrollX(unit * after + margin - viewPos); else setScrollY(unit * after + margin - viewPos);
    emit zoomChanged();
}

void CanvasItem::updatePlayhead() {
    const double x = playheadContentX();
    qreal at = x < 0 ? -1 : x - scrollX;
    if (at < leftMargin() - 0.5 || at > width()) at = -1;
    if (at == m_playheadX) return;
    m_playheadX = at;
    emit playheadMoved();
}

void CanvasItem::contentChanged() {
    emit contentSizeChanged();
    setScrollX(scrollX);
    setScrollY(scrollY);
    update();
}

void CanvasItem::geometryChange(const QRectF& n, const QRectF& o) {
    CrispItem::geometryChange(n, o);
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
    Hints::instance()->leave(this);
    m_held = { true, e->position(), e->globalPosition(), e->buttons(), e->modifiers() };
    QMouseEvent t = translated(e);
    canvasPress(&t);
    point(t.position(), e->modifiers());
    // the right button also opens the editor's context menu, if it has one
    if (e->button() == Qt::RightButton) canvasContextMenu(t.position().toPoint(), e->globalPosition().toPoint());
    e->accept();
}
void CanvasItem::mouseMoveEvent(QMouseEvent* e) {
    m_held.pos = e->position();
    m_held.global = e->globalPosition();
    m_held.buttons = e->buttons();
    m_held.modifiers = e->modifiers();
    QMouseEvent t = translated(e);
    canvasMove(&t);
    point(t.position(), e->modifiers());
    if (!m_held.on || pastEdge().isNull()) m_edge.stop();
    else if (!m_edge.isActive()) m_edge.start();
}
void CanvasItem::mouseReleaseEvent(QMouseEvent* e) {
    m_held.on = false;
    m_edge.stop();
    QMouseEvent t = translated(e);
    canvasRelease(&t);
    point(t.position(), e->modifiers());
}
void CanvasItem::point(const QPointF& pos, Qt::KeyboardModifiers mods) {
    const auto kind = cursorAt(pos, mods);
    if (!kind || int(*kind) == m_cursor) return;
    m_cursor = int(*kind);
    setCursor(cursors::of(*kind));
}
// The button was let go somewhere else (another window came in front): what was dragged stays there
void CanvasItem::mouseUngrabEvent() {
    m_edge.stop();
    if (!std::exchange(m_held.on, false)) return;
    const QPointF pos = m_held.pos + QPointF(scrollX, scrollY);
    QMouseEvent t(QEvent::MouseButtonRelease, pos, pos, m_held.global, Qt::LeftButton, Qt::NoButton, m_held.modifiers);
    canvasRelease(&t);
}

// How far the mouse is outside of the view, headers left out
QPointF CanvasItem::pastEdge() const {
    const Qt::Orientations ways = dragScrolls();
    const auto past = [](qreal v, qreal from, qreal to) { return v < from ? v - from : v > to ? v - to : 0.0; };
    return { ways & Qt::Horizontal ? past(m_held.pos.x(), leftMargin(), width()) : 0.0, ways & Qt::Vertical ? past(m_held.pos.y(), topMargin(), height()) : 0.0 };
}

void CanvasItem::scrollAtEdge() {
    const QPointF past = pastEdge();
    if (!m_held.on || past.isNull()) { m_edge.stop(); return; }
    // The further the mouse, the faster
    const auto speed = [](qreal d) { return d == 0 ? 0.0 : std::copysign(std::clamp(2 + std::abs(d) / 4, 2.0, 40.0), d); };
    const int x = scrollX, y = scrollY;
    scrollBy(speed(past.x()), speed(past.y()));
    if (x == scrollX && y == scrollY) return;
    const QPointF pos = m_held.pos + QPointF(scrollX, scrollY);
    QMouseEvent t(QEvent::MouseMove, pos, pos, m_held.global, Qt::NoButton, m_held.buttons, m_held.modifiers);
    canvasMove(&t);
}
void CanvasItem::mouseDoubleClickEvent(QMouseEvent* e) { QMouseEvent t = translated(e); canvasDoubleClick(&t); }

void CanvasItem::hoverMoveEvent(QHoverEvent* e) {
    const QPointF pos = e->position() + QPointF(scrollX, scrollY);
    QMouseEvent t(QEvent::MouseMove, pos, pos, mapToGlobal(e->position()), Qt::NoButton, Qt::NoButton, e->modifiers());
    canvasMove(&t);
    point(pos, e->modifiers());
    m_hover = e->position();
    if (!m_watchesKeys) { m_watchesKeys = true; qApp->installEventFilter(this); }
    QRectF part;
    const QString hint = canvasHint(pos, &part);
    Hints::instance()->hover(this, hint, part.translated(-scrollX, -scrollY));
}
// Ctrl, Alt or Shift under a mouse that does not move: the pointer says at once what they change
bool CanvasItem::eventFilter(QObject* o, QEvent* e) {
    if ((e->type() == QEvent::KeyPress || e->type() == QEvent::KeyRelease) && o == window() && !m_held.on) {
        const auto* k = static_cast<QKeyEvent*>(e);
        Qt::KeyboardModifier changed = Qt::NoModifier;
        if (k->key() == Qt::Key_Control) changed = Qt::ControlModifier;
        else if (k->key() == Qt::Key_Alt) changed = Qt::AltModifier;
        else if (k->key() == Qt::Key_Shift) changed = Qt::ShiftModifier;
        // (whether the modifiers of the event count the key itself depends on the system)
        if (changed != Qt::NoModifier) {
            Qt::KeyboardModifiers mods = k->modifiers();
            mods.setFlag(changed, e->type() == QEvent::KeyPress);
            point(m_hover + QPointF(scrollX, scrollY), mods);
        }
    }
    return CrispItem::eventFilter(o, e);
}
void CanvasItem::hoverLeaveEvent(QHoverEvent*) {
    if (std::exchange(m_watchesKeys, false)) qApp->removeEventFilter(this);
    Hints::instance()->leave(this);
    canvasHoverLeave();
}

void CanvasItem::wheelEvent(QWheelEvent* e) {
    if (canvasWheel(e)) { e->accept(); return; }
    // Ctrl + wheel, and the pinch of Windows precision touchpads (sent as Ctrl + wheel): zoom
    if (e->modifiers() & Qt::ControlModifier) {
        const double steps = e->angleDelta().y() / 120.0;
        zoomBy(e->modifiers() & Qt::ShiftModifier ? Qt::Vertical : Qt::Horizontal, std::pow(1.15, steps), e->modifiers() & Qt::ShiftModifier ? e->position().y() : e->position().x());
        e->accept();
        return;
    }
    // Alt + wheel: height (some systems turn the wheel sideways when Alt is held)
    if (e->modifiers() & Qt::AltModifier) {
        const int d = e->angleDelta().y() ? e->angleDelta().y() : e->angleDelta().x();
        zoomBy(Qt::Vertical, std::pow(1.15, d / 120.0), e->position().y());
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
            zoomBy(Qt::Horizontal, 1.0 + g->value(), g->position().x());
            e->accept();
            return true;
        }
        if (g->gestureType() == Qt::SmartZoomNativeGesture) {      // two-finger double tap: back to a normal zoom
            zoomBy(Qt::Horizontal, 0, g->position().x());
            e->accept();
            return true;
        }
    }
    return CrispItem::event(e);
}

} // namespace halfstar
