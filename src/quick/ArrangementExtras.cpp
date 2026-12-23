#include "ArrangementExtras.h"
#include "ui/Cursors.h"
#include "core/App.h"
#include "core/Gestures.h"
#include "core/Arranging.h"
#include "ui/widgets/Meter.h"

#include <QWheelEvent>
#include <cmath>

namespace halfstar {

// ---------------------------------------------------------------------------
// Faders of the track headers
// ---------------------------------------------------------------------------
TrackLevels::TrackLevels(QQuickItem* parent) : CrispItem(parent) {
    setAcceptedMouseButtons(Qt::LeftButton);
    setCursor(cursors::of(cursors::Kind::Pointer));
    setAntialiasing(true);
    setClip(true);
    connect(&UiClock::instance(), &UiClock::tick, this, &TrackLevels::tick);
    connect(&App::get(), &App::projectChanged, this, [this] { update(); });
    connect(&Theme::instance(), &Theme::changed, this, [this] { update(); });
}

void TrackLevels::setView(ArrangementView* v) {
    if (v == m_view) return;
    m_view = v;
    if (v) {
        connect(v, &CanvasItem::scrollChanged, this, [this] { update(); });
        connect(v, &CanvasItem::zoomChanged, this, [this] { update(); });
    }
    emit viewChanged();
}

void TrackLevels::tick() {
    if (!m_view || !isVisible()) return;
    std::vector<std::pair<int, float>> now;
    for (const auto& r : m_view->rows()) {
        if (!r.param.isEmpty()) continue;
        const float peak = std::max(App::get().engine().trackPeak(r.track, 0), App::get().engine().trackPeak(r.track, 1));
        const float db = peak > 1e-5f ? 20.f * std::log10(peak) : -90.f;
        now.push_back({ r.track, std::round(std::clamp((db + 54.f) / 57.f, 0.f, 1.f) * 100.f) / 100.f });
    }
    if (now != m_levels) { m_levels = std::move(now); update(); }
}

QRectF TrackLevels::faderRect(const ArrangementView::Row& r) const {
    return QRectF(35, r.y - m_view->scrollY - m_view->headH() + r.h - 17, ArrangementView::HEADER_W - 35 - 11, 10);
}

int TrackLevels::faderAt(const QPointF& p) const {
    if (m_track) return m_track;
    if (!m_view) return 0;
    for (const auto& r : m_view->rows())
        if (r.param.isEmpty() && r.h >= ArrangementView::FADER_MIN_H && faderRect(r).adjusted(-3, -2, 3, 3).contains(p)) return r.track;
    return 0;
}

void TrackLevels::paint(QPainter* p) {
    if (!m_view) return;
    const auto& t = Theme::c();
    auto g = App::get().project().lock();
    for (const auto& row : m_view->rows()) {
        if (!row.param.isEmpty() || row.h < ArrangementView::FADER_MIN_H) continue;
        const QRectF r = faderRect(row);
        if (r.bottom() < 0 || r.top() > height()) continue;
        const Track* tr = App::get().project().track(row.track);
        if (!tr) continue;
        float level = 0;
        for (const auto& [id, v] : m_levels) if (id == row.track) level = v;
        const QRectF groove(r.left(), r.center().y() - 2, r.width(), 4);
        p->setPen(Qt::NoPen);
        p->setBrush(t.dark ? QColor(0, 0, 0, 90) : QColor(0, 0, 0, 34));
        p->drawRoundedRect(groove, 2, 2);
        if (level > 0) {
            p->setBrush(level > 0.95f ? t.meterHigh : level > 0.84f ? t.meterMid : t.meterLow);
            p->drawRoundedRect(QRectF(groove.left(), groove.top(), std::max(4.0, groove.width() * level), 4), 2, 2);
        }
        const double x = r.left() + 3 + (r.width() - 6) * tr->volume;
        p->setBrush(tr->muted ? t.textDim : t.text);
        p->drawRoundedRect(QRectF(x - 3, r.top(), 6, r.height()), 1.5, 1.5);
    }
}

void TrackLevels::setVolume(double x) {
    auto& a = App::get();
    const double left = 35 + 3, width = ArrangementView::HEADER_W - 35 - 11 - 6;
    QString text;
    {
        auto g = a.project().lock();
        Track* t = a.project().track(m_track);
        if (!t) return;
        Gestures::instance().set(QStringLiteral("tr/%1/vol").arg(m_track), float(std::clamp((x - left) / width, 0.0, 1.0)), true);
        text = QStringLiteral("%1 · Volume %2").arg(t->name, volumeInfo().format(t->volume));
    }
    if (const auto all = a.tracksWith(m_track).size(); all > 1) text = QStringLiteral("%1 tracks, %2").arg(all).arg(text);
    emit a.statusMessage(text);
    update();
}

void TrackLevels::mousePressEvent(QMouseEvent* e) {
    m_track = faderAt(e->position());
    if (!m_track) { e->ignore(); return; }
    App::get().selectTrack(m_track);
    setVolume(e->position().x());
}
void TrackLevels::mouseMoveEvent(QMouseEvent* e) { if (m_track) setVolume(e->position().x()); }
void TrackLevels::mouseReleaseEvent(QMouseEvent*) {
    if (!m_track) return;
    Gestures::instance().release(QStringLiteral("tr/%1/vol").arg(m_track));
    m_track = 0;
    emit App::get().projectChanged();
    App::get().commit(QStringLiteral("Volume"));
}
void TrackLevels::mouseDoubleClickEvent(QMouseEvent* e) {
    const int id = faderAt(e->position());
    { auto g = App::get().project().lock(); if (Track* t = App::get().project().track(id)) t->volume = 0.8f; }
    m_track = 0;
    emit App::get().projectChanged();
    App::get().commit(QStringLiteral("Volume"));
}

// ---------------------------------------------------------------------------
// Overview
// ---------------------------------------------------------------------------
SongOverview::SongOverview(QQuickItem* parent) : CrispItem(parent) {
    setAcceptedMouseButtons(Qt::LeftButton);
    setCursor(cursors::of(cursors::Kind::Pointer));
    connect(&App::get(), &App::projectChanged, this, [this] { update(); });
    connect(&Theme::instance(), &Theme::changed, this, [this] { update(); });
}

void SongOverview::setView(ArrangementView* v) {
    if (v == m_view) return;
    m_view = v;
    if (v) {
        connect(v, &CanvasItem::scrollChanged, this, [this] { update(); });
        connect(v, &CanvasItem::zoomChanged, this, [this] { update(); });
        connect(v, &CanvasItem::contentSizeChanged, this, [this] { update(); });
    }
    emit viewChanged();
}

double SongOverview::songTicks() const {
    auto& p = App::get().project();
    auto g = p.lock();
    return std::max(p.songLengthTicks() + 4 * barTicks(), 32 * barTicks());
}

void SongOverview::paint(QPainter* p) {
    const auto& t = Theme::c();
    crisp::fill(*p, QRectF(0, 0, width(), height()), t.dark ? t.window.darker(112) : t.window);
    crisp::hline(*p, height() - 1, 0, width(), t.border);
    if (!m_view) return;
    const double left = 10, w = width() - 20, end = songTicks();
    auto x = [&](double tick) { return left + tick / end * w; };
    auto& pr = App::get().project();
    auto g = pr.lock();
    const double top = 5, h = height() - 11;
    const double lane = h / std::max<size_t>(4, pr.tracks.size());
    for (const auto& m : pr.markers) {
        const auto range = arranging::sectionAt(pr, m.tick);
        QColor c = arranging::sectionColor(m.name);
        c.setAlpha(t.dark ? 46 : 70);
        crisp::fill(*p, QRectF(x(range.start), 0, x(range.end) - x(range.start), height() - 1), c);
    }
    for (const auto& c : pr.clips) {
        pr.letSoundPass();
        const Track* tr = pr.track(c.track);
        const int i = pr.trackIndex(c.track);
        if (!tr || i < 0 || c.type == ClipType::Automation) continue;
        QColor col = c.color.isValid() ? c.color : tr->color;
        if (tr->muted || c.muted) col.setAlpha(90);
        crisp::fill(*p, QRectF(x(c.start), top + i * lane, std::max(1.0, x(c.start + c.length) - x(c.start)), std::max(1.0, lane - (lane > 3 ? 1 : 0))), col);
    }
    // what the view shows
    const double from = std::max(0.0, m_view->tickAt(m_view->scrollX + ArrangementView::HEADER_W)), to = m_view->tickAt(m_view->scrollX + m_view->width());
    const QRectF frame = crisp::snapped(*p, QRectF(x(from), 1, std::max(8.0, std::min(x(to), width() - 2) - x(from)), height() - 4));
    crisp::fill(*p, frame, t.dark ? QColor(255, 255, 255, 20) : QColor(255, 255, 255, 110));
    p->setPen(QPen(t.dark ? QColor(255, 255, 255, 110) : QColor(0, 0, 0, 90), 1));
    p->setBrush(Qt::NoBrush);
    p->drawRect(frame);
}

void SongOverview::go(double px) {
    if (!m_view) return;
    const double tick = (px - 10) / (width() - 20) * songTicks();
    m_view->setScrollX(m_view->xOf(tick) - ArrangementView::HEADER_W - (m_view->width() - ArrangementView::HEADER_W) / 2);
}

void SongOverview::wheelEvent(QWheelEvent* e) {
    if (m_view) m_view->setScrollX(m_view->scrollX - (e->angleDelta().y() + e->angleDelta().x()));
    e->accept();
}

} // namespace halfstar
