#pragma once
// The takes of a recording made over a loop, one above the other: drag across what is good in each of
// them, and it is what is heard. Under the arrangement, for the selected clip
#include "CrispItem.h"
#include "core/Takes.h"

#include <QColor>

namespace halfstar {

class TakesItem : public CrispItem {
    Q_OBJECT
    Q_PROPERTY(bool zoomed READ zoomed NOTIFY viewChanged)
public:
    explicit TakesItem(QQuickItem* parent = nullptr);
    void paint(QPainter* p) override;
    bool zoomed() const { return m_to - m_from < 0.9999; }

    static constexpr int ROW_H = 34, TOP_H = 16, LEFT_W = 66;
    double xOf(double tick) const;
    double tickAt(double x) const;
    QRectF row(int take) const { return QRectF(LEFT_W, TOP_H + take * ROW_H, std::max(1.0, width() - LEFT_W - 8), ROW_H - 3); }
    // The take is heard there; everywhere, when to is not after from
    void use(int take, int from = 0, int to = 0);
    void takeApart(int take);

signals:
    void viewChanged();

protected:
    void mousePressEvent(QMouseEvent* e) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void mouseReleaseEvent(QMouseEvent* e) override;
    void mouseDoubleClickEvent(QMouseEvent* e) override;
    void mouseUngrabEvent() override { m_drag = Drag::None; update(); }
    void hoverMoveEvent(QHoverEvent* e) override;
    void hoverLeaveEvent(QHoverEvent* e) override;
    void wheelEvent(QWheelEvent* e) override;
    void keyPressEvent(QKeyEvent* e) override;
    using CrispItem::describe;
    void describe() override;

private:
    enum class Drag { None, Paint, Joint };
    void refresh();
    void tick();
    int takeAt(double y) const;                     // -1: none
    int jointAt(const QPointF& at) const;           // between this part and the next one, -1: none
    int magnet(double tick, int except = -1) const; // sticks to the joints and to the ends
    std::pair<int, int> painted() const;            // what is being dragged over
    void menu(int take);

    int m_clip = 0;
    takes::Passage m_passage;
    Clip m_shown;                       // the clip that is selected, as it was drawn
    QColor m_color;
    double m_from = 0, m_to = 1;        // part of the passage that is seen
    Drag m_drag = Drag::None;
    int m_take = 0, m_joint = -1, m_anchor = 0, m_now = 0;
    double m_pressX = 0;
    bool m_moved = false;
    int m_hover = -1;
    double m_head = -1;                 // the playhead, in pixels
};

} // namespace halfstar
