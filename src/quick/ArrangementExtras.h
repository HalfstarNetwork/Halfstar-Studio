#pragma once
// Around the arrangement: the faders and levels of the track headers, and the song overview
#include "ArrangementView.h"

namespace halfstar {

// One small fader per track header, its groove filled by the level of the track. Separate from
// the arrangement: only this moves while playing.
class TrackLevels : public CrispItem {
    Q_OBJECT
    Q_PROPERTY(halfstar::ArrangementView* view READ view WRITE setView NOTIFY viewChanged)
public:
    explicit TrackLevels(QQuickItem* parent = nullptr);
    ArrangementView* view() const { return m_view; }
    void setView(ArrangementView* v);
    void paint(QPainter* p) override;
    bool contains(const QPointF& p) const override { return faderAt(p) != 0; }   // clicks elsewhere go to the header
signals:
    void viewChanged();
protected:
    void mousePressEvent(QMouseEvent* e) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void mouseReleaseEvent(QMouseEvent* e) override;
    void mouseDoubleClickEvent(QMouseEvent* e) override;
private:
    QRectF faderRect(const ArrangementView::Row& r) const;
    int faderAt(const QPointF& p) const;    // track id, 0 = none
    void setVolume(double x);
    void tick();
    ArrangementView* m_view = nullptr;
    std::vector<std::pair<int, float>> m_levels;    // track, 0..1
    int m_track = 0;
};

// The whole song in a strip; the frame is what the arrangement shows. Click or drag to go there.
class SongOverview : public CrispItem {
    Q_OBJECT
    Q_PROPERTY(halfstar::ArrangementView* view READ view WRITE setView NOTIFY viewChanged)
public:
    explicit SongOverview(QQuickItem* parent = nullptr);
    ArrangementView* view() const { return m_view; }
    void setView(ArrangementView* v);
    void paint(QPainter* p) override;
signals:
    void viewChanged();
protected:
    void mousePressEvent(QMouseEvent* e) override { e->accept(); go(e->position().x()); }
    void mouseMoveEvent(QMouseEvent* e) override { go(e->position().x()); }
    void wheelEvent(QWheelEvent* e) override;
private:
    double songTicks() const;
    void go(double x);
    ArrangementView* m_view = nullptr;
};

} // namespace halfstar
