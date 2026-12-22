#pragma once
// The sound an instrument is made of ("Graph": { "Kind": "sound" } in its descriptor), with the
// place it plays, and how far around it goes. Dragging moves the place.
#include "CrispItem.h"

#include <vector>

namespace halfstar {

class SoundMapItem : public CrispItem {
    Q_OBJECT
    Q_PROPERTY(int trackId MEMBER m_track NOTIFY sourceChanged)
    Q_PROPERTY(int position MEMBER m_position NOTIFY sourceChanged)     // numbers of the parameters, -1: none
    Q_PROPERTY(int spread MEMBER m_spread NOTIFY sourceChanged)         // in seconds, on each side
public:
    explicit SoundMapItem(QQuickItem* parent = nullptr);
    void paint(QPainter* p) override;

signals:
    void sourceChanged();

protected:
    void mousePressEvent(QMouseEvent* e) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void mouseReleaseEvent(QMouseEvent* e) override;
    void hoverEnterEvent(QHoverEvent* e) override;
    void hoverLeaveEvent(QHoverEvent* e) override;

private:
    void refresh();
    void moveTo(double x);
    int m_track = 0, m_position = -1, m_spread = -1;
    QString m_path;
    QColor m_color;
    float m_place = 0, m_around = 0;    // what is drawn
    bool m_valid = false;
};

} // namespace halfstar
