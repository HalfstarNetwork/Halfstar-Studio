#include "CrispItem.h"

#include "ui/Theme.h"

#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlProperty>
#include <QQuickWindow>
#include <QSGImageNode>
#include <cmath>

namespace halfstar {

CrispItem::CrispItem(QQuickItem* parent) : QQuickItem(parent) { setFlag(ItemHasContents); }

void CrispItem::geometryChange(const QRectF& n, const QRectF& o) {
    QQuickItem::geometryChange(n, o);
    update();
}

void CrispItem::itemChange(ItemChange change, const ItemChangeData& data) {
    if (change == ItemDevicePixelRatioHasChanged || change == ItemSceneChange || (change == ItemVisibleHasChanged && data.boolValue)) update();
    QQuickItem::itemChange(change, data);
}

QSGNode* CrispItem::updatePaintNode(QSGNode* old, UpdatePaintNodeData*) {
    const qreal dpr = window()->effectiveDevicePixelRatio();
    const QPointF origin = mapToScene(QPointF(0, 0)) * dpr;
    // the first pixel of the item, and how far before its edge it starts
    const QPointF first(std::floor(origin.x() + 0.01), std::floor(origin.y() + 0.01));
    const QPointF shift = origin - first;
    const QSize size(int(std::ceil(width() * dpr + shift.x() - 0.01)), int(std::ceil(height() * dpr + shift.y() - 0.01)));
    if (size.isEmpty() || size.width() > 16384 || size.height() > 16384) { delete old; return nullptr; }

    QImage image(size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    {
        QPainter p(&image);
        p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform, antialiasing());
        p.translate(shift);
        p.scale(dpr, dpr);
        p.setClipRect(QRectF(0, 0, width(), height()));
        paint(&p);
        if (m_byKey && hasActiveFocus()) {
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(Theme::c().accent, 2));
            p.drawRoundedRect(QRectF(1, 1, width() - 2, height() - 2), 6, 6);
        }
    }
    auto* node = static_cast<QSGImageNode*>(old);
    if (!node) {
        node = window()->createImageNode();
        node->setOwnsTexture(true);
        node->setFiltering(QSGTexture::Linear);
    }
    node->setTexture(window()->createTextureFromImage(image, QQuickWindow::TextureHasAlphaChannel));
    node->setRect(QRectF(-shift / dpr, QSizeF(size) / dpr));
    node->setSourceRect(QRectF(QPointF(0, 0), size));
    return node;
}

void CrispItem::focusInEvent(QFocusEvent* e) {
    QQuickItem::focusInEvent(e);
    m_byKey = e->reason() == Qt::TabFocusReason || e->reason() == Qt::BacktabFocusReason;
    describe();
    update();
}
void CrispItem::focusOutEvent(QFocusEvent* e) {
    QQuickItem::focusOutEvent(e);
    if (m_byKey) update();
}

void CrispItem::describe(int role, const QString& name, const QString& value) {
    QQmlContext* context = qmlContext(this);
    if (!context) return;
    const auto set = [&](const char* property, const QVariant& to) { QQmlProperty(this, QLatin1String(property), context).write(to); };
    set("Accessible.role", role);
    set("Accessible.name", name);
    set("Accessible.description", value);
}

namespace crisp {

QRectF snapped(const QPainter& p, const QRectF& r) {
    const QTransform t = p.combinedTransform();
    const double sx = t.m11(), sy = t.m22();
    if (sx <= 0 || sy <= 0) return r;
    auto x = [&](double v) { return (std::round(v * sx + t.dx()) - t.dx()) / sx; };
    auto y = [&](double v) { return (std::round(v * sy + t.dy()) - t.dy()) / sy; };
    return QRectF(QPointF(x(r.left()), y(r.top())), QPointF(x(r.right()), y(r.bottom())));
}

static void plain(QPainter& p, const QRectF& r, const QColor& c) {
    const bool aa = p.testRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::Antialiasing, false);
    p.fillRect(r, c);
    p.setRenderHint(QPainter::Antialiasing, aa);
}

void fill(QPainter& p, const QRectF& r, const QColor& c) { plain(p, snapped(p, r), c); }

void fill(QPainter& p, const std::vector<QRectF>& all, const QColor& c) {
    if (all.empty()) return;
    const QTransform t = p.combinedTransform();
    const double sx = t.m11(), sy = t.m22();
    if (sx <= 0 || sy <= 0) { for (const QRectF& r : all) fill(p, r, c); return; }
    // In pixels of the screen: nothing is left to compute for each of them
    static thread_local std::vector<QRect> pixels;
    pixels.clear();
    pixels.reserve(all.size());
    for (const QRectF& r : all) {
        const int left = int(std::lround(r.left() * sx + t.dx())), top = int(std::lround(r.top() * sy + t.dy()));
        const int right = int(std::lround(r.right() * sx + t.dx())), bottom = int(std::lround(r.bottom() * sy + t.dy()));
        if (right > left && bottom > top) pixels.emplace_back(left, top, right - left, bottom - top);
    }
    const bool aa = p.testRenderHint(QPainter::Antialiasing);
    const QTransform before = p.worldTransform();
    const QPen pen = p.pen();
    const QBrush brush = p.brush();
    p.setRenderHint(QPainter::Antialiasing, false);
    p.setWorldTransform(before * t.inverted());         // to pixels, whatever is around
    p.setPen(Qt::NoPen);
    p.setBrush(c);
    p.drawRects(pixels.data(), int(pixels.size()));
    p.setWorldTransform(before);
    p.setPen(pen);
    p.setBrush(brush);
    p.setRenderHint(QPainter::Antialiasing, aa);
}

void vline(QPainter& p, double x, double y0, double y1, const QColor& c, double width) {
    const QTransform t = p.combinedTransform();
    const double px = std::max(1.0, std::round(width * t.m11())) / t.m11();
    const double left = (std::floor(x * t.m11() + t.dx() + 0.01) - t.dx()) / t.m11();
    plain(p, QRectF(left, std::min(y0, y1), px, std::abs(y1 - y0)), c);
}

void hline(QPainter& p, double y, double x0, double x1, const QColor& c, double width) {
    const QTransform t = p.combinedTransform();
    const double px = std::max(1.0, std::round(width * t.m22())) / t.m22();
    const double top = (std::floor(y * t.m22() + t.dy() + 0.01) - t.dy()) / t.m22();
    plain(p, QRectF(std::min(x0, x1), top, std::abs(x1 - x0), px), c);
}

void line(QPainter& p, const QPointF& a, const QPointF& b) {
    const double w = std::max(1.0, p.pen().widthF());
    if (p.pen().style() == Qt::SolidLine && a.x() == b.x()) vline(p, a.x() - (w > 1 ? w / 2 : 0), a.y(), b.y(), p.pen().color(), w);
    else if (p.pen().style() == Qt::SolidLine && a.y() == b.y()) hline(p, a.y() - (w > 1 ? w / 2 : 0), a.x(), b.x(), p.pen().color(), w);
    else p.drawLine(a, b);
}

} // namespace crisp
} // namespace halfstar
