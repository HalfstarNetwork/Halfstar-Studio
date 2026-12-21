#pragma once
// Dragging a track header up or down to put it elsewhere in the list. Shared by the
// editors that show one header per track; they give the places, this keeps the state,
// draws the drop line and moves the track at the end.
#include <QPainter>
#include <vector>

namespace halfstar {

class TrackReorder {
public:
    struct Slot { int track; double top, bottom; };   // a track and its lanes, in list order

    void press(int track, double y) { m_track = track; m_y = m_pressY = y; m_active = false; m_gap = -1; }
    // Returns true while a drag is going on (it starts after a few pixels, a click stays a click)
    bool move(double y, const std::vector<Slot>& places);
    // Moves the track; returns true when a drag was going on
    bool release(const std::vector<Slot>& places);
    void cancel() { m_track = 0; m_active = false; }
    bool active() const { return m_active; }
    int track() const { return m_track; }
    void paint(QPainter& p, const QRectF& header, const std::vector<Slot>& places) const;

private:
    int gapAt(double y, const std::vector<Slot>& places) const;
    int m_track = 0;
    double m_pressY = 0, m_y = 0;
    bool m_active = false;
    int m_gap = -1;           // the track goes before places[m_gap] (places.size() = after the last)
};

} // namespace halfstar
