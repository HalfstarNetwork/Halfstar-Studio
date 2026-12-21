#pragma once
// The sound of a sampler track, to look at and to edit: zoom, handles for the start, the end and
// the loop, slices that are moved, added and deleted with the mouse
#include "CrispItem.h"
#include "audio/Sample.h"

#include <QColor>
#include <vector>

namespace halfstar {

class WaveformItem : public CrispItem {
    Q_OBJECT
    Q_PROPERTY(int trackId READ trackId WRITE setTrackId NOTIFY trackIdChanged)
    Q_PROPERTY(bool zoomed READ zoomed NOTIFY viewChanged)
public:
    explicit WaveformItem(QQuickItem* parent = nullptr);
    int trackId() const { return m_track; }
    void setTrackId(int id);
    bool zoomed() const { return m_to - m_from < 0.9999; }
    Q_INVOKABLE void zoom(double factor, double at = -1);   // at: place that stays still (pixels)
    Q_INVOKABLE void showAll();
    void paint(QPainter* p) override;

signals:
    void trackIdChanged();
    void viewChanged();

protected:
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void mouseDoubleClickEvent(QMouseEvent*) override;
    void hoverMoveEvent(QHoverEvent*) override;
    void hoverLeaveEvent(QHoverEvent*) override;
    void wheelEvent(QWheelEvent*) override;

private:
    enum class Part { None, Sound, Start, End, LoopStart, Slice, Bar };
    struct Hit { Part part = Part::None; int slice = -1; };
    // What the picture needs of the track, read once under the lock
    struct State {
        bool valid = false;
        QString path;
        std::vector<float> slices;      // empty when slicing is off
        float start = 0, end = 1, loopStart = 0, crossfade = 0;
        int loop = 0, root = 60;
        QColor color;
    };
    State state() const;
    QRectF area() const;                // of the waveform
    double xOf(double place) const;     // place in the sound (0..1) to pixels
    double placeOf(double x) const;
    Hit hitAt(const QPointF& pos, const State& s) const;
    void setView(double from, double to);
    void place(double at);              // moves what is being dragged
    void editSlices(const QString& label, std::vector<float> slices);
    void play(int key, bool on);
    void sliceMenu(const QPointF& pos, const State& s);

    int m_track = 0;
    double m_from = 0, m_to = 1;        // part of the sound that is shown
    Hit m_drag;
    double m_grab = 0;                  // distance between the mouse and the handle, or start of a pan
    bool m_moved = false;
    int m_playing = -1;                 // key held by the mouse
};

} // namespace halfstar
