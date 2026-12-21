#pragma once
// Base of everything painted with QPainter in the interface. The picture has exactly one
// pixel per pixel of the screen and starts on one, whatever the scale (125 %, 150 %...) and
// wherever the layout puts the item: nothing is resampled, so text and lines stay sharp.
#include <QImage>
#include <QPainter>
#include <QQuickItem>

namespace halfstar {

class CrispItem : public QQuickItem {
    Q_OBJECT
public:
    explicit CrispItem(QQuickItem* parent = nullptr);
    virtual void paint(QPainter* p) = 0;

protected:
    QSGNode* updatePaintNode(QSGNode* old, UpdatePaintNodeData*) override;
    void geometryChange(const QRectF& n, const QRectF& o) override;
    void itemChange(ItemChange change, const ItemChangeData& data) override;
};

// Shapes whose edges fall on pixels of the screen: always the same thickness, never blurred
namespace crisp {
QRectF snapped(const QPainter& p, const QRectF& r);              // same rectangle, edges on pixels
void fill(QPainter& p, const QRectF& r, const QColor& c);
// Horizontal or vertical line with the colour and width of the pen (others are drawn as usual)
void line(QPainter& p, const QPointF& a, const QPointF& b);
void vline(QPainter& p, double x, double y0, double y1, const QColor& c, double width = 1);
void hline(QPainter& p, double y, double x0, double x1, const QColor& c, double width = 1);
} // namespace crisp

} // namespace halfstar
