#pragma once
// The last seconds of the sound: time from left to right, from the bass at the bottom to the treble
#include "quick/CrispItem.h"

#include <QImage>
#include <deque>

namespace halfstar {

class SpectrogramMeter : public CrispItem {
    Q_OBJECT
    Q_PROPERTY(QString under READ under NOTIFY underChanged)    // the frequency and the note under the mouse
public:
    explicit SpectrogramMeter(QQuickItem* parent = nullptr);
    void paint(QPainter* p) override;
    QString under() const { return m_under; }
signals:
    void underChanged();
protected:
    void hoverMoveEvent(QHoverEvent* e) override;
    void hoverLeaveEvent(QHoverEvent*) override;
private:
    void feed();
    void clear();
    static constexpr int COLUMNS = 480;
    static constexpr double SECONDS = 8;
    QImage m_image;             // turns round: m_at is the next column
    int m_at = 0;
    double m_due = 0;           // samples until the next column
    std::vector<float> m_recent;
    QString m_under;
};

} // namespace halfstar
