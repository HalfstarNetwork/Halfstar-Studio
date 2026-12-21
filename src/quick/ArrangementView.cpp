#include "ArrangementView.h"
#include "core/App.h"
#include "core/Arranging.h"
#include "ui/BrowserPanel.h"
#include "ui/Icons.h"
#include "ui/TrackActions.h"
#include "ui/widgets/Meter.h"

#include <QFileInfo>
#include <QInputDialog>
#include <QKeyEvent>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QUrl>
#include <QWheelEvent>

namespace halfstar {

ArrangementView::ArrangementView(QQuickItem* parent) : CanvasItem(parent) {
    auto& a = App::get();
    connect(&a, &App::projectChanged, this, [this] { rebuildRows(); contentChanged(); syncLooping(); });
    connect(&a, &App::notesChanged, this, [this] { update(); });
    connect(&a, &App::trackSelected, this, [this] { update(); });
    connect(&a, &App::clipSelected, this, [this] { update(); });
    connect(&UiClock::instance(), &UiClock::tick, this, [this] { if (App::get().engine().isPlaying()) update(); });
    rebuildRows();
    syncLooping();
}

void ArrangementView::syncLooping() {
    bool on;
    { auto g = App::get().project().lock(); on = App::get().project().looping; }
    if (on != m_looping) { m_looping = on; emit loopingChanged(); }
}

void ArrangementView::setLooping(bool on) {
    auto& a = App::get();
    { auto g = a.project().lock(); if (a.project().looping == on) return; a.project().looping = on; }
    emit a.projectChanged();
}

void ArrangementView::setTool(int t) { if (int(m_tool) != t) { m_tool = Tool(t); emit toolChanged(); } }
void ArrangementView::setSnapTicks(int s) { s = std::max(1, s); if (s != m_snap) { m_snap = s; emit snapChanged(); } }
int ArrangementView::snap(double tick) const { return int(std::floor(tick / m_snap)) * m_snap; }

void ArrangementView::dragHover(qreal, qreal vy, bool active) {
    int t = -1;
    if (active) {
        const double y = vy + scrollY;
        if (y >= RULER_H) {
            const int r = rowAt(y);
            t = r >= 0 && m_rows[size_t(r)].param.isEmpty() ? r : (r >= 0 ? -1 : -2);
        }
    }
    if (t != m_dropRow) { m_dropRow = t; update(); }
}

void ArrangementView::dropItems(const QStringList& items, qreal vx, qreal vy) {
    const double y = vy + scrollY;
    m_dropRow = -1;
    update();
    if (y < RULER_H) return;
    const int r = rowAt(y);
    int trackId = 0;
    TrackKind kind = TrackKind::Audio;
    if (r >= 0) {
        if (!m_rows[size_t(r)].param.isEmpty()) return;
        auto g = App::get().project().lock();
        if (const Track* t = App::get().project().track(m_rows[size_t(r)].track)) { trackId = t->id; kind = t->kind; }
    }
    QStringList sounds;
    for (const QString& it : items) {
        if (isSoundItem(it) && (!trackId || kind == TrackKind::Audio)) sounds << it;   // audio clips
        else if (trackId && kind == TrackKind::Instrument) { dropOnTrack(trackId, it); trackId = 0; kind = TrackKind::Audio; }
        else if (isInstrumentItem(it) && !trackId) dropOnTrack(0, it);
    }
    if (!sounds.isEmpty()) dropFiles(sounds, vx, vy);
}

void ArrangementView::zoom(double f) {
    pxPerTick = std::clamp(pxPerTick * f, 0.02, 1.5);
    contentChanged();
}

void ArrangementView::zoomAround(double factor, qreal vx) {
    // keep the tick under the fingers / pointer in place
    const double tick = tickAt(vx + scrollX);
    if (factor <= 0) pxPerTick = 0.12; else pxPerTick = std::clamp(pxPerTick * factor, 0.02, 1.5);
    contentChanged();
    setScrollX(xOf(tick) - vx);
}

void ArrangementView::rebuildRows() {
    m_rows.clear();
    auto& a = App::get();
    auto g = a.project().lock();
    double y = RULER_H;
    for (auto& t : a.project().tracks) {
        m_rows.push_back({ t.id, QString(), y, LANE_H });
        y += LANE_H;
        for (const QString& param : t.automation) {
            m_rows.push_back({ t.id, param, y, AUTO_H });
            y += AUTO_H;
        }
    }
}

std::vector<TrackReorder::Slot> ArrangementView::trackPlaces() const {
    std::vector<TrackReorder::Slot> out;
    for (const Row& r : m_rows) {
        if (r.param.isEmpty()) out.push_back({ r.track, r.y, r.y + r.h });
        else if (!out.empty()) out.back().bottom = r.y + r.h;   // automation lanes go with their track
    }
    return out;
}

QSize ArrangementView::contentSize() const {
    auto& a = App::get();
    auto g = a.project().lock();
    const int len = std::max(a.project().songLengthTicks() + 16 * TICKS_PER_BAR, 64 * TICKS_PER_BAR);
    const double bottom = m_rows.empty() ? RULER_H : m_rows.back().y + m_rows.back().h;
    return { int(xOf(len)), int(bottom) + LANE_H };
}

int ArrangementView::rowAt(double y) const {
    for (size_t i = 0; i < m_rows.size(); ++i)
        if (y >= m_rows[i].y && y < m_rows[i].y + m_rows[i].h) return int(i);
    return -1;
}

int ArrangementView::rowOfClip(const Clip& c) const {
    for (size_t i = 0; i < m_rows.size(); ++i) {
        const Row& r = m_rows[i];
        if (r.track != c.track) continue;
        if (c.type == ClipType::Automation ? r.param == c.paramId : r.param.isEmpty()) return int(i);
    }
    return -1;
}

QRectF ArrangementView::clipRect(const Clip& c) const {
    const int row = rowOfClip(c);
    if (row < 0) return {};
    const Row& r = m_rows[size_t(row)];
    return QRectF(xOf(c.start), r.y + 2, std::max(4.0, c.length * pxPerTick), r.h - 4);
}

int ArrangementView::sourceLengthTicks(const Clip& c) const {
    SamplePtr s = SampleCache::instance().get(c.audioPath);
    if (!s) return c.length;
    const double bpm = (c.tempoSync && c.sourceBpm > 1) ? c.sourceBpm : App::get().project().bpm;
    return int(s->seconds() * bpm / 60.0 * PPQ);
}

int ArrangementView::clipAt(const QPointF& pt, bool* nearRight) const {
    auto& p = App::get().project();
    for (int i = int(p.clips.size()) - 1; i >= 0; --i) {
        const QRectF r = clipRect(p.clips[size_t(i)]);
        if (r.isValid() && r.contains(pt)) {
            if (nearRight) *nearRight = pt.x() > r.right() - std::min(8.0, r.width() / 3);
            return p.clips[size_t(i)].id;
        }
    }
    return -1;
}

void ArrangementView::drawClip(QPainter& p, const Clip& c, bool selected) {
    const auto& t = Theme::c();
    auto& pr = App::get().project();
    const QRectF r = clipRect(c);
    if (!r.isValid()) return;
    const Track* tr = pr.track(c.track);
    QColor col = tr && tr->color.isValid() ? tr->color : t.accent;
    QString title;
    int links = 1;
    switch (c.type) {
    case ClipType::Notes:
        title = c.name.isEmpty() ? (tr ? tr->name : QString()) : c.name;
        links = pr.linkedCount(c.patternId);
        break;
    case ClipType::Audio: title = QFileInfo(c.audioPath).completeBaseName(); break;
    case ClipType::Automation: {
        ParamRef ref = resolveParam(pr, c.paramId);
        title = ref.valid() ? ref.info.name : c.paramId;
        col = t.accent2;
        break;
    }
    }
    // Clip: a solid title band in the track colour over a tinted body
    const double band = std::min(15.0, r.height() * 0.4);
    QColor body = col;
    body.setAlpha(t.dark ? 46 : 52);
    const QColor bandCol = t.dark ? col.darker(115) : col;
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath shape;
    shape.addRoundedRect(r.adjusted(0.5, 0.5, -0.5, -0.5), 3, 3);
    p.setPen(Qt::NoPen);
    p.setBrush(body);
    p.drawPath(shape);
    p.save();
    p.setClipPath(shape);
    p.fillRect(QRectF(r.left(), r.top(), r.width(), band), bandCol);
    p.restore();
    p.setBrush(Qt::NoBrush);
    p.setPen(selected ? QPen(t.dark ? QColor(255, 255, 255) : QColor(0x1f, 0x20, 0x23), 1.5) : QPen(bandCol, 1));
    p.drawPath(shape);
    p.setRenderHint(QPainter::Antialiasing, false);
    QFont f = font();
    f.setPointSizeF(7.5);
    f.setWeight(QFont::DemiBold);
    p.setFont(f);
    const int luma = (bandCol.red() * 299 + bandCol.green() * 587 + bandCol.blue() * 114) / 1000;
    p.setPen(luma > 150 ? QColor(0x1d, 0x1d, 0x1f) : QColor(255, 255, 255));
    QString label = title;
    if (links > 1) label += QStringLiteral("  ⟳%1").arg(links);
    p.drawText(QRectF(r.left() + 5, r.top(), r.width() - 8, band), Qt::AlignVCenter | Qt::AlignLeft,
               p.fontMetrics().elidedText(label, Qt::ElideRight, int(r.width() - 8)));

    const QRectF inner(r.left() + 2, r.top() + band + 3, r.width() - 4, r.height() - band - 5);
    p.save();
    p.setClipRect(inner);
    if (c.type == ClipType::Notes) {
        const Pattern* pat = pr.pattern(c.patternId);
        if (pat && !pat->notes.empty()) {
            int lo = 127, hi = 0;
            for (auto& n : pat->notes) { lo = std::min(lo, n.key); hi = std::max(hi, n.key); }
            const double range = std::max(6, hi - lo + 1);
            const int plen = std::max(TICKS_PER_STEP, pat->length);
            p.setPen(Qt::NoPen);
            p.setBrush(t.dark ? col.lighter(140) : col.darker(140));
            for (int rep = 0; rep * plen < c.length + c.offset; ++rep)
                for (auto& n : pat->notes) {
                    const int st = rep * plen + n.start - c.offset;
                    if (st < 0 || st >= c.length || n.start >= plen) continue;
                    const double y = inner.bottom() - (n.key - lo + 1) / range * (inner.height() - 2);
                    p.drawRect(QRectF(xOf(c.start + st), y, std::max(1.5, n.length * pxPerTick - 1), 2.5));
                }
            // Pattern repeats inside the clip
            p.setPen(QPen(QColor(col.red(), col.green(), col.blue(), 90), 1, Qt::DotLine));
            for (int rep = 1; rep * plen - c.offset < c.length; ++rep) {
                const double x = xOf(c.start + rep * plen - c.offset);
                p.drawLine(QPointF(x, inner.top()), QPointF(x, inner.bottom()));
            }
        }
    } else if (c.type == ClipType::Audio) {
        SamplePtr s = SampleCache::instance().get(c.audioPath);
        if (s && !s->peaks.empty()) {
            const double srcLen = sourceLengthTicks(c);
            p.setPen(t.dark ? col.lighter(120) : col.darker(130));
            const double mid = inner.center().y(), h = inner.height() / 2;
            for (int x = int(inner.left()); x < int(inner.right()); ++x) {
                const double tick = tickAt(x) - c.start + c.offset;
                if (tick < 0 || tick >= srcLen) continue;
                const size_t idx = size_t(tick / srcLen * s->peaks.size());
                const double v = s->peaks[std::min(idx, s->peaks.size() - 1)] * h * c.gain;
                p.drawLine(QPointF(x, mid - v), QPointF(x, mid + v));
            }
        }
    } else {
        p.setRenderHint(QPainter::Antialiasing);
        QPainterPath path;
        for (size_t i = 0; i < c.points.size(); ++i) {
            const QPointF pt(xOf(c.start + c.points[i].tick - c.offset), inner.bottom() - c.points[i].value * inner.height());
            if (i == 0) path.moveTo(pt); else path.lineTo(pt);
        }
        p.setPen(QPen(col, 2));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
        p.setBrush(t.text);
        p.setPen(Qt::NoPen);
        for (auto& pt : c.points)
            p.drawEllipse(QPointF(xOf(c.start + pt.tick - c.offset), inner.bottom() - pt.value * inner.height()), 3.5, 3.5);
    }
    p.restore();
}

void ArrangementView::drawHeader(QPainter& p, const Row& row, double hx) {
    const auto& t = Theme::c();
    auto& a = App::get();
    const Track* tr = a.project().track(row.track);
    if (!tr) return;
    const QRectF r(hx, row.y, HEADER_W, row.h);
    const bool sel = a.selectedTrack() == tr->id && row.param.isEmpty();
    p.fillRect(r, sel ? t.panelAlt : t.panel);
    p.setPen(t.border);
    p.drawLine(r.bottomLeft(), r.bottomRight());
    QFont f = font();
    if (!row.param.isEmpty()) {
        // Automation lane header
        ParamRef ref = resolveParam(a.project(), row.param);
        f.setPointSizeF(8);
        p.setFont(f);
        p.setPen(t.textDim);
        p.drawText(r.adjusted(22, 0, -24, 0), Qt::AlignVCenter | Qt::AlignLeft,
                   p.fontMetrics().elidedText(QStringLiteral("↳ ") + (ref.valid() ? ref.info.name : row.param), Qt::ElideRight, HEADER_W - 50));
        p.drawText(QRectF(hx + HEADER_W - 22, row.y, 16, row.h), Qt::AlignCenter, QStringLiteral("×"));
        return;
    }
    p.fillRect(QRectF(hx, r.top(), 4, row.h), tr->color);
    f.setPointSizeF(9);
    f.setWeight(sel ? QFont::DemiBold : QFont::Normal);
    p.setFont(f);
    p.setPen(tr->muted ? t.textDim : t.text);
    p.drawText(QRectF(hx + 12, r.top() + 6, HEADER_W - 70, 18), Qt::AlignLeft | Qt::AlignVCenter,
               p.fontMetrics().elidedText(tr->name, Qt::ElideRight, HEADER_W - 74));
    f.setPointSizeF(7.5);
    f.setWeight(QFont::Normal);
    p.setFont(f);
    p.setPen(t.textDim);
    p.drawText(QRectF(hx + 12, r.top() + 26, HEADER_W - 70, 16), Qt::AlignLeft | Qt::AlignVCenter, trackKindLabel(*tr));
    // M and S buttons
    p.setRenderHint(QPainter::Antialiasing);
    const QString labels[] = { QStringLiteral("M"), QStringLiteral("S") };
    const bool states[] = { tr->muted, tr->solo };
    for (int i = 0; i < 2; ++i) {
        const QRectF b(hx + HEADER_W - 50 + i * 22, r.top() + 8, 19, 17);
        const QColor on = i == 0 ? QColor(0xe5, 0xa7, 0x2b) : QColor(0x3b, 0x8d, 0xe0);
        p.setPen(QPen(states[i] ? on : t.border, 1));
        p.setBrush(states[i] ? on : t.raised);
        p.drawRoundedRect(b.adjusted(0.5, 0.5, -0.5, -0.5), 3, 3);
        p.setPen(states[i] ? (i == 0 ? QColor(0x1d, 0x1d, 0x1f) : QColor(255, 255, 255)) : t.textDim);
        QFont bf = f;
        bf.setWeight(QFont::DemiBold);
        p.setFont(bf);
        p.drawText(b, Qt::AlignCenter, labels[i]);
    }
    p.setRenderHint(QPainter::Antialiasing, false);
}

void ArrangementView::paintCanvas(QPainter& p, const QRect& vis) {
    const auto& t = Theme::c();
    auto& a = App::get();
    auto g = a.project().lock();
    Project& pr = a.project();

    p.fillRect(vis, t.field);
    for (const Row& row : m_rows) {
        const QRectF r(HEADER_W, row.y, cw() - HEADER_W, row.h);
        if (!r.intersects(vis)) continue;
        if (!row.param.isEmpty()) p.fillRect(r, t.dark ? t.field.darker(108) : t.panelAlt);
        if (row.param.isEmpty() && row.track == a.selectedTrack()) p.fillRect(r, t.dark ? QColor(255, 255, 255, 6) : QColor(0, 0, 0, 8));
        p.setPen(t.border);
        p.drawLine(r.bottomLeft(), r.bottomRight());
    }
    // Grid
    for (int tick = 0; xOf(tick) < cw(); tick += PPQ) {
        const double x = xOf(tick);
        if (x < vis.left() - 1 || x > vis.right() + 1) continue;
        if (tick % TICKS_PER_BAR != 0 && pxPerTick * PPQ < 18) continue;   // beats only when there is room
        p.setPen(tick % TICKS_PER_BAR == 0 ? t.gridMajor : t.gridMinor);
        p.drawLine(QPointF(x, RULER_H), QPointF(x, ch()));
    }
    // Loop section
    // Outside the loop section is shaded slightly when looping
    if (pr.looping) {
        const QColor shade = t.dark ? QColor(0, 0, 0, 40) : QColor(0, 0, 0, 14);
        p.fillRect(QRectF(HEADER_W, RULER_H, std::max(0.0, xOf(pr.loopStart) - HEADER_W), ch()), shade);
        p.fillRect(QRectF(xOf(pr.loopEnd), RULER_H, cw(), ch()), shade);
    }
    // Clips
    for (auto& c : pr.clips) {
        const QRectF r = clipRect(c);
        if (r.isValid() && r.intersects(vis)) drawClip(p, c, c.id == a.selectedClip());
    }

    // Ruler (pinned to the top)
    const int ry = scrollY;
    p.fillRect(QRectF(0, ry, cw(), RULER_H), t.panel);
    p.setPen(t.border);
    p.drawLine(QPointF(0, ry + RULER_H - 0.5), QPointF(cw(), ry + RULER_H - 0.5));
    QFont f = font();
    f.setPointSizeF(8);
    p.setFont(f);
    const int barStep = pxPerTick * TICKS_PER_BAR < 40 ? 4 : 1;
    for (int bar = 0; xOf(bar * TICKS_PER_BAR) < cw(); bar += barStep) {
        const double x = xOf(bar * TICKS_PER_BAR);
        p.setPen(t.gridMajor);
        p.drawLine(QPointF(x, ry + RULER_H - 7), QPointF(x, ry + RULER_H));
        p.setPen(t.textDim);
        p.drawText(QPointF(x + 4, ry + SECTION_H + 12), QString::number(bar + 1));
    }
    drawSections(p, vis);
    // Loop bracket (drag it in the ruler's lower band)
    const QRectF loopR(xOf(pr.loopStart), ry + RULER_H - 9, (pr.loopEnd - pr.loopStart) * pxPerTick, 7);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(pr.looping ? t.accent : t.textDim);
    p.drawRoundedRect(loopR, 2, 2);
    p.setRenderHint(QPainter::Antialiasing, false);

    // Playhead
    {
        const double x = xOf(a.engine().positionTicks());
        const double top = ry + SECTION_H;
        p.setPen(QPen(t.accent, 1.5));
        p.drawLine(QPointF(x, top), QPointF(x, ch()));
        QPolygonF tri;
        tri << QPointF(x - 5, top) << QPointF(x + 5, top) << QPointF(x, top + 7);
        p.setBrush(t.accent);
        p.setPen(Qt::NoPen);
        p.drawPolygon(tri);
    }

    // Track headers (pinned to the left)
    const int hx = scrollX;
    for (const Row& row : m_rows)
        if (QRectF(hx, row.y, HEADER_W, row.h).intersects(vis)) drawHeader(p, row, hx);
    {
        const double bottom = rowsBottom();
        p.fillRect(QRectF(hx, bottom, HEADER_W, ch() - bottom), t.panel);
        // "Add track" row under the last track
        const QRectF add(hx, bottom, HEADER_W, ADD_H);
        const bool hot = m_dropRow == -2 || m_hoverAdd;
        if (hot) p.fillRect(add, t.hover);
        Icons::get(Icons::Id::Plus).paint(&p, QRect(int(add.left()) + 12, int(add.center().y()) - 7, 14, 14));
        p.setFont(Theme::uiFont(9.5));
        p.setPen(hot ? t.text : t.textDim);
        p.drawText(add.adjusted(34, 0, -6, 0), Qt::AlignVCenter | Qt::AlignLeft,
                   m_dropRow == -2 ? QStringLiteral("Drop here for a new track") : QStringLiteral("Add track"));
    }
    m_reorder.paint(p, QRectF(hx, vis.top(), HEADER_W, vis.height()), trackPlaces());
    if (m_dropRow >= 0 && m_dropRow < int(m_rows.size())) {
        const Row& row = m_rows[size_t(m_dropRow)];
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(t.accent, 2));
        p.setBrush(QColor(t.accent.red(), t.accent.green(), t.accent.blue(), 30));
        p.drawRoundedRect(QRectF(hx + 1, row.y + 1, cw() - hx - 2, row.h - 2), 5, 5);
        p.setRenderHint(QPainter::Antialiasing, false);
    }
    p.fillRect(QRectF(hx, ry, HEADER_W, RULER_H), t.panel);
    p.setPen(t.border);
    p.drawLine(QPointF(hx, ry + RULER_H - 0.5), QPointF(hx + HEADER_W, ry + RULER_H - 0.5));
    p.drawLine(QPointF(hx + HEADER_W - 0.5, ry), QPointF(hx + HEADER_W - 0.5, ch()));
    if (m_rows.empty()) {
        p.setPen(t.textDim);
        p.drawText(QRectF(hx + HEADER_W + 20, ry + RULER_H + 20, 520, 60), Qt::AlignLeft | Qt::TextWordWrap,
                   QStringLiteral("No track yet. Click “Add track”, or drag sounds and instruments from the Browser here."));
    }
}

// ---------------------------------------------------------------------------
// Song sections
// ---------------------------------------------------------------------------
void ArrangementView::drawSections(QPainter& p, const QRect& vis) {
    const auto& t = Theme::c();
    const Project& pr = App::get().project();
    const int ry = scrollY;
    p.setPen(t.border);
    p.drawLine(QPointF(vis.left(), ry + SECTION_H - 0.5), QPointF(vis.right(), ry + SECTION_H - 0.5));
    if (pr.markers.empty()) {
        p.setPen(t.textDim);
        p.drawText(QRectF(scrollX + HEADER_W + 8, ry, 400, SECTION_H), Qt::AlignVCenter | Qt::AlignLeft,
                   QStringLiteral("Click here to name the parts of the song: Intro, Verse, Drop…"));
        return;
    }
    QFont f = Theme::uiFont(7.5, QFont::DemiBold);
    p.setFont(f);
    p.setRenderHint(QPainter::Antialiasing);
    for (const auto& m : pr.markers) {
        const auto range = arranging::sectionAt(pr, m.tick);
        const QRectF r(xOf(range.start) + 0.5, ry + 2, (range.end - range.start) * pxPerTick - 1.5, SECTION_H - 4);
        if (!r.intersects(vis)) continue;
        const QColor col = arranging::sectionColor(m.name);
        QColor fill = col;
        fill.setAlpha(t.dark ? 90 : 120);
        p.setPen(Qt::NoPen);
        p.setBrush(fill);
        p.drawRoundedRect(r, 3, 3);
        p.fillRect(QRectF(r.left(), r.top(), 3, r.height()), col);
        p.setPen(t.text);
        // the name stays readable when the start of a long section is scrolled away
        const double left = std::max(r.left() + 7, double(scrollX + HEADER_W + 6));
        if (r.right() - left > 14)
            p.drawText(QRectF(left, r.top(), r.right() - left - 2, r.height()), Qt::AlignVCenter | Qt::AlignLeft,
                       p.fontMetrics().elidedText(m.name, Qt::ElideRight, int(r.right() - left - 2)));
    }
    p.setRenderHint(QPainter::Antialiasing, false);
}

void ArrangementView::fillSectionNames(QMenu* menu, const std::function<void(const QString&)>& pick) {
    for (const QString& n : arranging::sectionNames()) menu->addAction(n, [pick, n] { pick(n); });
    menu->addSeparator();
    menu->addAction(QStringLiteral("Other name…"), [pick] {
        bool ok = false;
        const QString n = QInputDialog::getText(nullptr, QStringLiteral("Song section"), QStringLiteral("Name:"), QLineEdit::Normal, {}, &ok);
        if (ok && !n.trimmed().isEmpty()) pick(n.trimmed());
    });
}

void ArrangementView::addSection(int tick, const QString& name) {
    auto& a = App::get();
    {
        auto g = a.project().lock();
        std::erase_if(a.project().markers, [tick](const Marker& m) { return m.tick == tick; });
        a.project().markers.push_back({ tick, name });
        a.project().sortMarkers();
    }
    emit a.projectChanged();
    a.commit(QStringLiteral("Section: %1").arg(name));
}

void ArrangementView::sectionContextMenu(int tick, const QPoint& globalPos) {
    auto& a = App::get();
    arranging::SectionRange r;
    QString name;
    {
        auto g = a.project().lock();
        r = arranging::sectionAt(a.project(), tick);
        if (r.index >= 0 && tick >= r.end) r.index = -1;
        if (r.index >= 0) name = a.project().markers[size_t(r.index)].name;
    }
    const int bar = tick / TICKS_PER_BAR * TICKS_PER_BAR;
    QMenu m;
    if (r.index < 0) {
        fillSectionNames(&m, [this, bar](const QString& n) { addSection(bar, n); });
    } else {
        if (bar != r.start) fillSectionNames(m.addMenu(QStringLiteral("New section at bar %1").arg(bar / TICKS_PER_BAR + 1)),
                                             [this, bar](const QString& n) { addSection(bar, n); });
        fillSectionNames(m.addMenu(QStringLiteral("Rename “%1”").arg(menuText(name))), [this, r](const QString& n) { addSection(r.start, n); });
        m.addSeparator();
        m.addAction(QStringLiteral("Duplicate this part of the song"), [this, r] {
            editTime(QStringLiteral("Duplicate section"), [r](Project& p) { arranging::duplicateTime(p, r.start, r.end); });
        });
        m.addAction(QStringLiteral("Delete this part of the song"), [this, r] {
            editTime(QStringLiteral("Delete section"), [r](Project& p) { arranging::removeTime(p, r.start, r.end); });
        });
        m.addAction(QStringLiteral("Remove the name only"), [this, r] {
            editTime(QStringLiteral("Remove section name"), [r](Project& p) { p.markers.erase(p.markers.begin() + r.index); });
        });
    }
    m.exec(globalPos);
}

void ArrangementView::editTime(const QString& label, const std::function<void(Project&)>& fn) {
    auto& a = App::get();
    { auto g = a.project().lock(); fn(a.project()); }
    a.notifyChanged(true);
    a.commit(label);
}

void ArrangementView::duplicateSection() {
    editTime(QStringLiteral("Duplicate section"), [](Project& p) {
        const int length = p.loopEnd - p.loopStart;
        arranging::duplicateTime(p, p.loopStart, p.loopEnd);
        // the copy becomes the loop section, ready to be changed (or duplicated again)
        p.loopStart += length;
        p.loopEnd += length;
    });
}

// "Song" button: edits that apply to every track at once
void ArrangementView::showSectionMenu() {
    auto& a = App::get();
    int start, end;
    { auto g = a.project().lock(); start = a.project().loopStart; end = a.project().loopEnd; }
    const QString bars = QStringLiteral("bars %1 – %2").arg(start / TICKS_PER_BAR + 1).arg(end / TICKS_PER_BAR);
    QMenu m;
    m.addAction(QStringLiteral("Duplicate %1").arg(bars), this, [this] { duplicateSection(); });
    m.addAction(QStringLiteral("Insert empty bars before %1").arg(start / TICKS_PER_BAR + 1), this, [this, start, end] {
        editTime(QStringLiteral("Insert bars"), [start, end](Project& p) { arranging::insertTime(p, start, end - start); });
    });
    m.addAction(QStringLiteral("Delete %1").arg(bars), this, [this, start, end] {
        editTime(QStringLiteral("Delete bars"), [start, end](Project& p) { arranging::removeTime(p, start, end); });
    });
    m.addSeparator();
    fillSectionNames(m.addMenu(QStringLiteral("Name %1").arg(bars)), [this, start](const QString& n) { addSection(start, n); });
    m.exec(QCursor::pos());
}

void ArrangementView::splitClip(int clipId, int tick) {
    auto& pr = App::get().project();
    Clip* c = pr.clip(clipId);
    if (!c || tick <= c->start || tick >= c->start + c->length) return;
    Clip right = *c;
    right.id = pr.newId();
    const int cut = tick - c->start;
    right.start = tick;
    right.length = c->length - cut;
    right.offset = c->offset + cut;
    if (c->type == ClipType::Automation) {
        right.points.clear();
        std::vector<AutoPoint> left;
        for (auto& p : c->points) (p.tick < c->offset + cut ? left : right.points).push_back(p);
        c->points = left;
    }
    c->length = cut;
    pr.clips.push_back(right);
}

void ArrangementView::duplicateSelected(bool linked) {
    auto& a = App::get();
    int id;
    {
        auto g = a.project().lock();
        Clip* c = a.project().clip(a.selectedClip());
        if (!c) return;
        id = a.project().duplicateClip(c->id, c->start + c->length, linked).id;
    }
    a.selectClip(id);
    a.notifyChanged(true);
    a.commit(linked ? QStringLiteral("Duplicate clip (linked)") : QStringLiteral("Duplicate clip"));
}

void ArrangementView::deleteSelected() {
    auto& a = App::get();
    {
        auto g = a.project().lock();
        if (!a.project().clip(a.selectedClip())) return;
        a.project().removeClip(a.selectedClip());
    }
    a.selectClip(0);
    a.notifyChanged(true);
    a.commit(QStringLiteral("Delete clip"));
}

void ArrangementView::canvasPress(QMouseEvent* e) {
    auto& a = App::get();
    const QPointF pt = e->position();
    m_pressPos = pt;
    m_changed = false;

    // Ruler: playhead (top) or loop section (bottom band, or Shift+drag)
    if (pt.y() < scrollY + SECTION_H && pt.x() > scrollX + HEADER_W) {
        // Song sections: click loops the section (the Sequencer shows it), empty space adds one
        const int bar = std::max(0, int(std::floor(tickAt(pt.x()) / TICKS_PER_BAR)) * TICKS_PER_BAR);
        if (e->button() != Qt::LeftButton) return;
        arranging::SectionRange r;
        {
            auto g = a.project().lock();
            r = arranging::sectionAt(a.project(), int(tickAt(pt.x())));
            if (r.index >= 0 && tickAt(pt.x()) >= r.end) r.index = -1; // past the end of the song: a new section
            if (r.index >= 0) { a.project().loopStart = r.start; a.project().loopEnd = std::max(r.end, r.start + TICKS_PER_BAR); }
        }
        if (r.index < 0) { sectionContextMenu(bar, e->globalPosition().toPoint()); return; }
        if (!a.engine().isPlaying()) a.engine().setPosition(r.start);
        emit a.projectChanged();
        return;
    }
    if (pt.y() < scrollY + RULER_H && pt.x() > scrollX + HEADER_W) {
        if (e->button() != Qt::LeftButton) return;
        const int tick = std::max(0, snap(tickAt(pt.x())));
        if (pt.y() > scrollY + RULER_H - 11 || (e->modifiers() & Qt::ShiftModifier)) {
            m_drag = Drag::Loop;
            m_loopAnchor = std::max(0, int(std::floor(tickAt(pt.x()) / TICKS_PER_BAR)) * TICKS_PER_BAR);
            {
                auto g = a.project().lock();
                a.project().loopStart = m_loopAnchor;
                a.project().loopEnd = m_loopAnchor + TICKS_PER_BAR;
            }
            emit a.projectChanged();
            return;
        }
        m_drag = Drag::Seek;
        a.engine().setPosition(tick);
        update();
        return;
    }

    const int rowIdx = rowAt(pt.y());
    // Track headers
    if (pt.x() < scrollX + HEADER_W) {
        if (rowIdx < 0) {
            if (e->button() == Qt::LeftButton && pt.y() >= rowsBottom() && pt.y() < rowsBottom() + ADD_H) {
                QMenu m;
                fillAddTrackMenu(&m);
                m.exec(e->globalPosition().toPoint());
            }
            return;
        }
        const Row row = m_rows[size_t(rowIdx)];
        a.selectTrack(row.track);
        if (e->button() != Qt::LeftButton) return;
        if (!row.param.isEmpty()) {
            if (pt.x() > scrollX + HEADER_W - 24) {
                // Remove the automation lane and its clips
                {
                    auto g = a.project().lock();
                    if (Track* t = a.project().track(row.track)) t->automation.removeAll(row.param);
                    auto& cl = a.project().clips;
                    cl.erase(std::remove_if(cl.begin(), cl.end(), [&](const Clip& c) {
                                 return c.type == ClipType::Automation && c.track == row.track && c.paramId == row.param;
                             }), cl.end());
                }
                a.notifyChanged(false);
                a.commit(QStringLiteral("Remove automation"));
            }
            return;
        }
        const double bx = pt.x() - (scrollX + HEADER_W - 50);
        if (pt.y() - row.y >= 8 && pt.y() - row.y <= 26 && bx >= 0 && bx < 44) {
            const bool solo = bx >= 22;
            {
                auto g = a.project().lock();
                if (Track* t = a.project().track(row.track)) (solo ? t->solo : t->muted) = !(solo ? t->solo : t->muted);
            }
            emit a.projectChanged();
            a.commit(solo ? QStringLiteral("Solo") : QStringLiteral("Mute"));
            return;
        }
        m_reorder.press(row.track, pt.y());
        return;
    }

    auto g = a.project().lock();
    Project& pr = a.project();
    bool nearRight = false;
    int id = clipAt(pt, &nearRight);
    const auto tool = m_tool;
    if (e->button() != Qt::LeftButton) return;

    if (tool == Tool::Eraser) {
        if (id < 0) return;
        pr.removeClip(id);
        g.unlock();
        a.notifyChanged(true);
        a.commit(QStringLiteral("Delete clip"));
        return;
    }
    if (tool == Tool::Scissors) {
        if (id >= 0) {
            splitClip(id, snap(tickAt(pt.x())));
            g.unlock();
            a.notifyChanged(true);
            a.commit(QStringLiteral("Split clip"));
        }
        return;
    }

    if (id < 0) {
        if (rowIdx < 0) return;
        const Row row = m_rows[size_t(rowIdx)];
        const Track* tr = pr.track(row.track);
        if (!tr) return;
        g.unlock();
        a.selectTrack(row.track);
        g.lock();
        if (!row.param.isEmpty()) {
            // New automation clip
            ParamRef ref = resolveParam(pr, row.param);
            if (!ref.valid()) return;
            Clip c;
            c.id = pr.newId();
            c.type = ClipType::Automation;
            c.track = row.track;
            c.paramId = row.param;
            c.start = std::max(0, int(std::floor(tickAt(pt.x()) / TICKS_PER_BAR)) * TICKS_PER_BAR);
            c.length = 4 * TICKS_PER_BAR;
            c.points = { { 0, ref.norm() }, { c.length, ref.norm() } };
            pr.clips.push_back(c);
            id = c.id;
        } else if (tr->isInstrument()) {
            // New empty note clip (one bar)
            const int start = std::max(0, int(std::floor(tickAt(pt.x()) / TICKS_PER_BAR)) * TICKS_PER_BAR);
            id = pr.addNoteClip(row.track, start, TICKS_PER_BAR).id;
        } else {
            return;
        }
        m_changed = true;
    }
    Clip* c = pr.clip(id);
    if (!c) return;
    // Ctrl/Alt + drag: drag a linked copy
    if (!m_changed && (e->modifiers() & (Qt::ControlModifier | Qt::AltModifier))) {
        c = &pr.duplicateClip(id, c->start, !(e->modifiers() & Qt::ShiftModifier));
        id = c->id;
        m_changed = true;
    }
    m_dragClip = id;
    m_orig = *c;

    // Automation: click in the body to add / move a point
    const QRectF r = clipRect(*c);
    if (c->type == ClipType::Automation && pt.y() > r.top() + 16 && !nearRight) {
        const double inH = r.height() - 19;
        int best = -1;
        for (size_t i = 0; i < c->points.size(); ++i) {
            const QPointF pp(xOf(c->start + c->points[i].tick - c->offset), r.bottom() - 2 - c->points[i].value * inH);
            if (QLineF(pp, pt).length() < 9) best = int(i);
        }
        if (best < 0) {
            AutoPoint ap;
            ap.tick = std::clamp(int(tickAt(pt.x())) - c->start + c->offset, 0, c->length + c->offset);
            ap.value = float(std::clamp((r.bottom() - 2 - pt.y()) / inH, 0.0, 1.0));
            auto it = std::upper_bound(c->points.begin(), c->points.end(), ap.tick, [](int t, const AutoPoint& p) { return t < p.tick; });
            best = int(it - c->points.begin());
            c->points.insert(it, ap);
            m_changed = true;
        }
        m_dragPoint = best;
        m_drag = Drag::AutoPoint;
        g.unlock();
        a.selectClip(id);
        update();
        return;
    }
    m_drag = nearRight ? Drag::Resize : Drag::Move;
    const int track = c->track;
    g.unlock();
    a.selectTrack(track);
    a.selectClip(id);
    update();
}

void ArrangementView::canvasMove(QMouseEvent* e) {
    auto& a = App::get();
    const QPointF pt = e->position();
    if (m_reorder.track()) {
        if (m_reorder.move(pt.y(), trackPlaces())) setCursor(Qt::ClosedHandCursor);
        update();
        return;
    }
    if (m_drag == Drag::None) {
        const bool overAdd = pt.x() < scrollX + HEADER_W && pt.y() >= rowsBottom() && pt.y() < rowsBottom() + ADD_H;
        if (overAdd != m_hoverAdd) { m_hoverAdd = overAdd; update(); }
        if (overAdd) { setCursor(Qt::PointingHandCursor); return; }
        auto g = a.project().lock();
        bool nr = false;
        const int id = clipAt(pt, &nr);
        if (pt.y() < scrollY + RULER_H) setCursor(Qt::PointingHandCursor);
        else setCursor(id >= 0 ? (nr ? Qt::SizeHorCursor : (m_tool == Tool::Scissors ? Qt::IBeamCursor : Qt::OpenHandCursor))
                               : Qt::ArrowCursor);
        return;
    }
    if (m_drag == Drag::Seek) {
        a.engine().setPosition(std::max(0, snap(tickAt(pt.x()))));
        update();
        return;
    }
    if (m_drag == Drag::Loop) {
        const int bar = std::max(0, int(std::floor(tickAt(pt.x()) / TICKS_PER_BAR)) * TICKS_PER_BAR);
        {
            auto g = a.project().lock();
            a.project().loopStart = std::min(m_loopAnchor, bar);
            a.project().loopEnd = std::max(m_loopAnchor, bar) + TICKS_PER_BAR;
        }
        m_changed = true;
        emit a.projectChanged();
        return;
    }
    auto g = a.project().lock();
    Clip* c = a.project().clip(m_dragClip);
    if (!c) return;
    const int dt = int(tickAt(pt.x()) - tickAt(m_pressPos.x()));
    if (m_drag == Drag::Move) {
        c->start = std::max(0, snap(m_orig.start + dt + snapTicks() / 2));
        // Note and audio clips can move to another track of the same kind
        const int row = rowAt(pt.y());
        if (row >= 0 && c->type != ClipType::Automation) {
            const Row& target = m_rows[size_t(row)];
            const Track* tt = a.project().track(target.track);
            if (target.param.isEmpty() && tt &&
                ((c->type == ClipType::Notes && tt->isInstrument()) || (c->type == ClipType::Audio && tt->kind == TrackKind::Audio)))
                c->track = target.track;
        }
    } else if (m_drag == Drag::Resize) {
        const int end = snap(m_orig.start + m_orig.length + dt + snapTicks() / 2);
        c->length = std::max(snapTicks(), end - c->start);
    } else if (m_drag == Drag::AutoPoint && m_dragPoint >= 0 && m_dragPoint < int(c->points.size())) {
        const QRectF r = clipRect(*c);
        auto& ap = c->points[size_t(m_dragPoint)];
        const int lo = m_dragPoint > 0 ? c->points[size_t(m_dragPoint - 1)].tick : 0;
        const int hi = m_dragPoint + 1 < int(c->points.size()) ? c->points[size_t(m_dragPoint + 1)].tick : c->length + c->offset;
        ap.tick = std::clamp(int(tickAt(pt.x())) - c->start + c->offset, lo, hi);
        ap.value = float(std::clamp((r.bottom() - 2 - pt.y()) / (r.height() - 19), 0.0, 1.0));
    }
    m_changed = true;
    update();
}

void ArrangementView::canvasRelease(QMouseEvent*) {
    auto& a = App::get();
    if (m_reorder.track()) {
        m_reorder.release(trackPlaces());
        setCursor(Qt::ArrowCursor);
        update();
        return;
    }
    if (m_changed) {
        a.notifyChanged(m_drag != Drag::AutoPoint && m_drag != Drag::Loop);
        a.commit(m_drag == Drag::Loop ? QStringLiteral("Loop section") : QStringLiteral("Arrangement"));
    }
    m_drag = Drag::None;
    m_changed = false;
    m_dragPoint = -1;
}

void ArrangementView::canvasDoubleClick(QMouseEvent* e) {
    auto& a = App::get();
    const QPointF pt = e->position();
    if (pt.y() < scrollY + SECTION_H) return;
    if (pt.y() < scrollY + RULER_H) {
        // Double-click the ruler: toggle looping
        { auto g = a.project().lock(); a.project().looping = !a.project().looping; }
        emit a.projectChanged();
        return;
    }
    if (pt.x() < scrollX + HEADER_W) {
        const int row = rowAt(pt.y());
        if (row >= 0 && m_rows[size_t(row)].param.isEmpty()) {
            bool instrument;
            { auto g = a.project().lock(); const Track* t = a.project().track(m_rows[size_t(row)].track); instrument = t && t->isInstrument(); }
            if (instrument) a.openInstrument(m_rows[size_t(row)].track);
        }
        return;
    }
    int id;
    ClipType type = ClipType::Audio;
    {
        auto g = a.project().lock();
        id = clipAt(pt);
        if (Clip* c = a.project().clip(id)) type = c->type;
    }
    if (id >= 0 && type == ClipType::Notes) a.openPianoRoll(id, int(tickAt(pt.x())));
}

void ArrangementView::addAutomationLane(int trackId, const QPoint& globalPos) {
    auto& a = App::get();
    QMenu m;
    {
        auto g = a.project().lock();
        const Track* t = a.project().track(trackId);
        if (!t) return;
        auto add = [&](QMenu* menu, const QString& id) {
            ParamRef r = resolveParam(a.project(), id);
            if (!r.valid()) return;
            QAction* act = menu->addAction(r.info.name);
            act->setEnabled(!t->automation.contains(id));
            QObject::connect(act, &QAction::triggered, [trackId, id] {
                auto& a = App::get();
                { auto g = a.project().lock(); if (Track* t = a.project().track(trackId)) t->automation << id; }
                emit a.projectChanged();
                a.commit(QStringLiteral("Add automation lane"));
            });
        };
        const QString base = QStringLiteral("tr/%1/").arg(trackId);
        add(&m, base + QStringLiteral("vol"));
        add(&m, base + QStringLiteral("pan"));
        if (t->isInstrument()) {
            auto* inst = m.addMenu(QStringLiteral("Instrument"));
            for (size_t i = 0; i < instrumentParams(t->type).size(); ++i) add(inst, base + QStringLiteral("p/%1").arg(i));
        }
        for (auto& e : t->effects) {
            if (e.type == EffectType::Vst3) continue;
            auto* fx = m.addMenu(effectName(e.type));
            for (size_t i = 0; i < effectParams(e.type).size(); ++i) add(fx, QStringLiteral("fx/%1/%2/%3").arg(trackId).arg(e.uid).arg(i));
        }
    }
    m.exec(globalPos);
}

void ArrangementView::canvasContextMenu(const QPoint& cpos, const QPoint& gpos) {
    auto& a = App::get();
    const QPointF pt = cpos;
    if (pt.y() < scrollY + SECTION_H) {
        if (pt.x() > scrollX + HEADER_W) sectionContextMenu(std::max(0, int(tickAt(pt.x()))), gpos);
        return;
    }
    if (pt.y() < scrollY + RULER_H) {
        QMenu m;
        bool looping;
        { auto g = a.project().lock(); looping = a.project().looping; }
        QAction* act = m.addAction(QStringLiteral("Loop playback"));
        act->setCheckable(true);
        act->setChecked(looping);
        connect(act, &QAction::toggled, this, [](bool on) {
            auto& a = App::get();
            { auto g = a.project().lock(); a.project().looping = on; }
            emit a.projectChanged();
        });
        m.exec(gpos);
        return;
    }
    const int rowIdx = rowAt(pt.y());
    if (pt.x() < scrollX + HEADER_W) {
        if (rowIdx < 0) {
            QMenu m;
            fillAddTrackMenu(&m);
            m.exec(gpos);
            return;
        }
        const int trackId = m_rows[size_t(rowIdx)].track;
        QMenu m;
        m.addAction(QStringLiteral("Add automation lane…"), this, [this, trackId, gpos] { addAutomationLane(trackId, gpos); });
        m.addAction(QStringLiteral("Track options…"), this, [trackId, gpos] { showTrackMenu(trackId, gpos); });
        m.exec(gpos);
        return;
    }
    int id;
    ClipType type = ClipType::Notes;
    int links = 1;
    {
        auto g = a.project().lock();
        id = clipAt(pt);
        if (Clip* c = a.project().clip(id)) { type = c->type; links = c->type == ClipType::Notes ? a.project().linkedCount(c->patternId) : 1; }
    }
    if (id < 0) return;
    a.selectClip(id);
    QMenu m;
    if (type == ClipType::Notes) {
        m.addAction(Icons::get(Icons::Id::Piano), QStringLiteral("Open in piano roll"), this, [id] { App::get().openPianoRoll(id); });
        m.addSeparator();
        m.addAction(QStringLiteral("Duplicate (linked)\tCtrl+D"), this, [this] { duplicateSelected(true); });
        m.addAction(QStringLiteral("Duplicate (independent)\tCtrl+Shift+D"), this, [this] { duplicateSelected(false); });
        QAction* unique = m.addAction(QStringLiteral("Make unique"), this, [id] {
            auto& a = App::get();
            { auto g = a.project().lock(); a.project().makeUnique(id); }
            a.notifyChanged(false);
            a.commit(QStringLiteral("Make unique"));
        });
        unique->setEnabled(links > 1);
    } else {
        m.addAction(QStringLiteral("Duplicate\tCtrl+D"), this, [this] { duplicateSelected(false); });
    }
    m.addAction(QStringLiteral("Loop this clip"), this, [id] {
        auto& a = App::get();
        {
            auto g = a.project().lock();
            Clip* c = a.project().clip(id);
            if (!c) return;
            a.project().loopStart = c->start / TICKS_PER_BAR * TICKS_PER_BAR;
            a.project().loopEnd = std::max(a.project().loopStart + TICKS_PER_BAR, (c->start + c->length + TICKS_PER_BAR - 1) / TICKS_PER_BAR * TICKS_PER_BAR);
            a.project().looping = true;
        }
        a.engine().setPosition(a.project().loopStart);
        emit a.projectChanged();
        a.commit(QStringLiteral("Loop section"));
    });
    m.addSeparator();
    m.addAction(Icons::get(Icons::Id::Trash), QStringLiteral("Delete\tDel"), this, [this] { deleteSelected(); });
    m.exec(gpos);
}

void ArrangementView::dropFiles(const QStringList& urls, qreal vx, qreal vy) {
    auto& a = App::get();
    const QPointF pt(vx + scrollX, vy + scrollY);
    const int rowIdx = rowAt(pt.y());
    int start = std::max(0, snap(tickAt(pt.x())));
    int targetTrack = 0;
    {
        auto g = a.project().lock();
        if (rowIdx >= 0) {
            const Track* t = a.project().track(m_rows[size_t(rowIdx)].track);
            if (t && t->kind == TrackKind::Audio && m_rows[size_t(rowIdx)].param.isEmpty()) targetTrack = t->id;
        }
    }
    int lastClip = 0;
    for (const QString& u : urls) {
        const QString path = u.startsWith(QStringLiteral("file:")) ? QUrl(u).toLocalFile() : u;
        if (!BrowserPanel::isAudio(path)) continue;
        QString err;
        SamplePtr s = SampleCache::instance().get(path, &err);
        if (!s) { emit a.statusMessage(err); continue; }
        auto g = a.project().lock();
        Project& pr = a.project();
        // Dropped outside an audio track: a new audio track named after the file
        const int track = targetTrack ? targetTrack : pr.addTrack(TrackKind::Audio, InstrumentType::Sampler, QFileInfo(path).completeBaseName().left(24)).id;
        Clip c;
        c.id = pr.newId();
        c.type = ClipType::Audio;
        c.track = track;
        c.start = start;
        c.audioPath = path;
        const double secs = s->seconds();
        c.sourceBpm = SampleCache::guessBpm(path, secs, pr.bpm);
        c.tempoSync = c.sourceBpm > 0 && secs > 1.0; // loops follow the tempo, one-shots don't
        const double bpm = c.tempoSync ? c.sourceBpm : pr.bpm;
        c.length = std::max(TICKS_PER_STEP, int(secs * bpm / 60.0 * PPQ));
        if (c.tempoSync) c.length = std::max(TICKS_PER_BAR, int(std::round(double(c.length) / TICKS_PER_BAR)) * TICKS_PER_BAR);
        pr.clips.push_back(c);
        ++pr.structureVersion;
        lastClip = c.id;
        if (!targetTrack) start = c.start; // several files: one track each, same position
    }
    if (!lastClip) return;
    a.selectClip(lastClip);
    a.notifyChanged(true);
    a.commit(QStringLiteral("Add audio clip"));
}

void ArrangementView::keyPressEvent(QKeyEvent* e) {
    if (e->key() == Qt::Key_Delete || e->key() == Qt::Key_Backspace) { deleteSelected(); return; }
    if ((e->modifiers() & Qt::ControlModifier) && e->key() == Qt::Key_D) {
        duplicateSelected(!(e->modifiers() & Qt::ShiftModifier));
        return;
    }
    CanvasItem::keyPressEvent(e);
}

} // namespace halfstar
