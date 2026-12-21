#include "TrackReorder.h"
#include "core/App.h"
#include "ui/Theme.h"
#include "ui/TrackActions.h"

#include <cmath>

namespace halfstar {

int TrackReorder::gapAt(double y, const std::vector<Slot>& places) const {
    for (size_t i = 0; i < places.size(); ++i)
        if (y < (places[i].top + places[i].bottom) / 2) return int(i);
    return int(places.size());
}

bool TrackReorder::move(double y, const std::vector<Slot>& places) {
    if (!m_track) return false;
    m_y = y;
    if (!m_active && std::abs(y - m_pressY) > 6) m_active = true;
    if (m_active) m_gap = gapAt(y, places);
    return m_active;
}

bool TrackReorder::release(const std::vector<Slot>& places) {
    const int track = m_track, gap = m_gap;
    const bool was = m_active;
    cancel();
    if (!was || gap < 0) return was;
    int before = 0;
    if (gap < int(places.size())) before = places[size_t(gap)].track;
    else if (!places.empty()) {
        // After the last one shown: the list may go on with tracks this editor does not show
        auto& p = App::get().project();
        auto g = p.lock();
        const size_t next = size_t(p.trackIndex(places.back().track) + 1);
        if (next < p.tracks.size()) before = p.tracks[next].id;
    }
    moveTrack(track, before);
    return true;
}

void TrackReorder::paint(QPainter& p, const QRectF& header, const std::vector<Slot>& places) const {
    if (!m_active || places.empty()) return;
    const auto& t = Theme::c();
    for (const Slot& s : places)
        if (s.track == m_track) {
            QColor veil = t.panel;
            veil.setAlpha(150);
            p.fillRect(QRectF(header.left(), s.top, header.width(), s.bottom - s.top), veil);
        }
    const double y = m_gap < int(places.size()) ? places[size_t(m_gap)].top : places.back().bottom;
    p.setPen(Qt::NoPen);
    p.setBrush(t.accent);
    p.drawRect(QRectF(header.left(), y - 1.5, header.width(), 3));
}

} // namespace halfstar
