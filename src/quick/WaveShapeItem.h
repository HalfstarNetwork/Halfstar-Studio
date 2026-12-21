#pragma once
// The wave of an oscillator, drawn by its plugin: the one that plays, among those that its position
// goes through. Dragging up or down moves the position.
#include "CrispItem.h"

#include <vector>

namespace halfstar {

class WaveShapeItem : public CrispItem {
    Q_OBJECT
    Q_PROPERTY(int instrument MEMBER m_type NOTIFY sourceChanged)
    Q_PROPERTY(QString prefix MEMBER m_prefix NOTIFY sourceChanged)     // "tr/<track>/p/"
    Q_PROPERTY(int which MEMBER m_which NOTIFY sourceChanged)
    Q_PROPERTY(int position MEMBER m_position NOTIFY sourceChanged)     // number of the parameter
    Q_PROPERTY(QString name MEMBER m_name NOTIFY sourceChanged)
public:
    explicit WaveShapeItem(QQuickItem* parent = nullptr);
    void paint(QPainter* p) override;

signals:
    void sourceChanged();

protected:
    void mousePressEvent(QMouseEvent* e) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void mouseReleaseEvent(QMouseEvent* e) override;
    void mouseDoubleClickEvent(QMouseEvent* e) override;
    void hoverEnterEvent(QHoverEvent* e) override;
    void hoverLeaveEvent(QHoverEvent* e) override;

private:
    void refresh();
    void set(float value);
    QString param() const { return m_prefix + QString::number(m_position); }
    int m_type = -1, m_which = 0, m_position = -1;
    QString m_prefix, m_name;
    std::vector<float> m_values;
    bool m_drag = false, m_moved = false;
    double m_lastY = 0;
};

} // namespace halfstar
