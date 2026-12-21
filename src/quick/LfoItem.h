#pragma once
// The movement of an LFO, with a dot where the song is. A shape drawn by hand is edited here:
// click to add a point, drag points and the middle of the lines, right-click for the rest
#include "CrispItem.h"
#include "core/Project.h"

namespace halfstar {

class LfoItem : public CrispItem {
    Q_OBJECT
    Q_PROPERTY(int lfo READ lfo WRITE setLfo NOTIFY lfoChanged)
    Q_PROPERTY(bool drawn READ drawn NOTIFY drawnChanged)       // by hand: the shape can be changed
public:
    explicit LfoItem(QQuickItem* parent = nullptr);
    int lfo() const { return m_shown.id; }
    void setLfo(int id);
    bool drawn() const;
    void paint(QPainter* p) override;

    Q_INVOKABLE void showShapes();      // menu of the ready-made movements, at the cursor
    void useShape(const std::vector<AutoPoint>& points);
    QPointF pointOf(const AutoPoint& p) const;

signals:
    void lfoChanged();
    void drawnChanged();

protected:
    void mousePressEvent(QMouseEvent* e) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void mouseReleaseEvent(QMouseEvent* e) override;
    void mouseDoubleClickEvent(QMouseEvent* e) override;
    void hoverEnterEvent(QHoverEvent* e) override;
    void hoverMoveEvent(QHoverEvent* e) override;
    void hoverLeaveEvent(QHoverEvent* e) override;

private:
    enum class Part { None, Point, Bend };
    struct Hit { Part part = Part::None; int index = -1; };
    Hit hitAt(QPointF at) const;
    QRectF area() const;
    QPointF bendOf(int i) const;        // handle in the middle of the line after point i
    AutoPoint placeAt(QPointF at, bool free) const;
    void tick();
    void write(bool commit, const QString& label = {});
    void pointMenu(int i);
    Lfo m_shown;                        // what is drawn
    double m_at = -1;                   // place in the cycles that are drawn (0..1), -1 when nothing plays
    Hit m_hover, m_grab;
};

} // namespace halfstar
