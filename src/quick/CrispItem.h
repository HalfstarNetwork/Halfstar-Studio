#pragma once
// Base of everything painted with QPainter in the interface. The picture has exactly one
// pixel per pixel of the screen and starts on one, whatever the scale (125 %, 150 %...) and
// wherever the layout puts the item: nothing is resampled, so text and lines stay sharp.
#include <QImage>
#include <QAccessible>
#include <QPainter>
#include <QQuickItem>
#include <algorithm>
#include <cmath>
#include <vector>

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
    // Reached with Tab: a line is drawn around it
    void focusInEvent(QFocusEvent* e) override;
    void focusOutEvent(QFocusEvent* e) override;
    // What a screen reader says of it. Its value is in the properties value, from and to
    void describe(int role, const QString& name, const QString& value);
    virtual void describe() {}      // calls the one above; asked when the keyboard comes to it

private:
    bool m_byKey = false;
};

// A quick mouse tells few of the places it went by: goes through all of them, a few pixels apart, up to where it is
template <class F> void alongMouse(QPointF from, QPointF to, F place) {
    const int parts = std::max(1, int(std::ceil(std::abs(to.x() - from.x()) / 3)));
    for (int i = 1; i <= parts; ++i) place(from + (to - from) * i / parts);
}

// Shapes whose edges fall on pixels of the screen: always the same thickness, never blurred
namespace crisp {
QRectF snapped(const QPainter& p, const QRectF& r);              // same rectangle, edges on pixels
void fill(QPainter& p, const QRectF& r, const QColor& c);
void fill(QPainter& p, const std::vector<QRectF>& all, const QColor& c);      // many of one colour, at once
// Horizontal or vertical line with the colour and width of the pen (others are drawn as usual)
void line(QPainter& p, const QPointF& a, const QPointF& b);
void vline(QPainter& p, double x, double y0, double y1, const QColor& c, double width = 1);
void hline(QPainter& p, double y, double x0, double x1, const QColor& c, double width = 1);
} // namespace crisp

} // namespace halfstar
