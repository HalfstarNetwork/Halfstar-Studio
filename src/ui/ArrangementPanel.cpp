#include "ArrangementPanel.h"
#include "BrowserPanel.h"
#include "Icons.h"
#include "Theme.h"
#include "TrackActions.h"
#include "core/App.h"
#include "widgets/Meter.h"

#include <QButtonGroup>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QToolButton>
#include <QVBoxLayout>

namespace halfstar {

// ===========================================================================
// Canvas
// ===========================================================================
ArrangementCanvas::ArrangementCanvas(ArrangementPanel* panel) : QWidget(panel), m_panel(panel) {
    setAcceptDrops(true);
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    auto& a = App::get();
    connect(&a, &App::projectChanged, this, [this] { rebuildRows(); resize(sizeHint()); update(); });
    connect(&a, &App::notesChanged, this, qOverload<>(&QWidget::update));
    connect(&a, &App::trackSelected, this, qOverload<>(&QWidget::update));
    connect(&a, &App::clipSelected, this, qOverload<>(&QWidget::update));
    connect(&UiClock::instance(), &UiClock::tick, this, [this] { if (App::get().engine().isPlaying()) update(); });
    rebuildRows();
}

void ArrangementCanvas::rebuildRows() {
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

QSize ArrangementCanvas::sizeHint() const {
    auto& a = App::get();
    auto g = a.project().lock();
    const int len = std::max(a.project().songLengthTicks() + 16 * TICKS_PER_BAR, 64 * TICKS_PER_BAR);
    const double bottom = m_rows.empty() ? RULER_H : m_rows.back().y + m_rows.back().h;
    // fill the visible area so lanes, grid and headers reach the bottom
    const int viewH = parentWidget() ? parentWidget()->height() : 0;
    return { int(xOf(len)), std::max(int(bottom) + LANE_H, viewH) };
}

int ArrangementCanvas::rowAt(double y) const {
    for (size_t i = 0; i < m_rows.size(); ++i)
        if (y >= m_rows[i].y && y < m_rows[i].y + m_rows[i].h) return int(i);
    return -1;
}

int ArrangementCanvas::rowOfClip(const Clip& c) const {
    for (size_t i = 0; i < m_rows.size(); ++i) {
        const Row& r = m_rows[i];
        if (r.track != c.track) continue;
        if (c.type == ClipType::Automation ? r.param == c.paramId : r.param.isEmpty()) return int(i);
    }
    return -1;
}

QRectF ArrangementCanvas::clipRect(const Clip& c) const {
    const int row = rowOfClip(c);
    if (row < 0) return {};
    const Row& r = m_rows[size_t(row)];
    return QRectF(xOf(c.start), r.y + 2, std::max(4.0, c.length * pxPerTick), r.h - 4);
}

int ArrangementCanvas::sourceLengthTicks(const Clip& c) const {
    SamplePtr s = SampleCache::instance().get(c.audioPath);
    if (!s) return c.length;
    const double bpm = (c.tempoSync && c.sourceBpm > 1) ? c.sourceBpm : App::get().project().bpm;
    return int(s->seconds() * bpm / 60.0 * PPQ);
}

int ArrangementCanvas::clipAt(const QPointF& pt, bool* nearRight) const {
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

void ArrangementCanvas::drawClip(QPainter& p, const Clip& c, bool selected) {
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
    QFont f = p.font();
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

void ArrangementCanvas::drawHeader(QPainter& p, const Row& row, double hx) {
    const auto& t = Theme::c();
    auto& a = App::get();
    const Track* tr = a.project().track(row.track);
    if (!tr) return;
    const QRectF r(hx, row.y, HEADER_W, row.h);
    const bool sel = a.selectedTrack() == tr->id && row.param.isEmpty();
    p.fillRect(r, sel ? t.panelAlt : t.panel);
    p.setPen(t.border);
    p.drawLine(r.bottomLeft(), r.bottomRight());
    QFont f = p.font();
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

void ArrangementCanvas::paintEvent(QPaintEvent* ev) {
    const auto& t = Theme::c();
    auto& a = App::get();
    QPainter p(this);
    const QRect vis = ev->rect();
    auto g = a.project().lock();
    Project& pr = a.project();

    p.fillRect(vis, t.field);
    for (const Row& row : m_rows) {
        const QRectF r(HEADER_W, row.y, width() - HEADER_W, row.h);
        if (!r.intersects(vis)) continue;
        if (!row.param.isEmpty()) p.fillRect(r, t.dark ? t.field.darker(108) : t.panelAlt);
        if (row.param.isEmpty() && row.track == a.selectedTrack()) p.fillRect(r, t.dark ? QColor(255, 255, 255, 6) : QColor(0, 0, 0, 8));
        p.setPen(t.border);
        p.drawLine(r.bottomLeft(), r.bottomRight());
    }
    // Grid
    for (int tick = 0; xOf(tick) < width(); tick += PPQ) {
        const double x = xOf(tick);
        if (x < vis.left() - 1 || x > vis.right() + 1) continue;
        if (tick % TICKS_PER_BAR != 0 && pxPerTick * PPQ < 18) continue;   // beats only when there is room
        p.setPen(tick % TICKS_PER_BAR == 0 ? t.gridMajor : t.gridMinor);
        p.drawLine(QPointF(x, RULER_H), QPointF(x, height()));
    }
    // Loop section
    // Outside the loop section is shaded slightly when looping
    if (pr.looping) {
        const QColor shade = t.dark ? QColor(0, 0, 0, 40) : QColor(0, 0, 0, 14);
        p.fillRect(QRectF(HEADER_W, RULER_H, std::max(0.0, xOf(pr.loopStart) - HEADER_W), height()), shade);
        p.fillRect(QRectF(xOf(pr.loopEnd), RULER_H, width(), height()), shade);
    }
    // Clips
    for (auto& c : pr.clips) {
        const QRectF r = clipRect(c);
        if (r.isValid() && r.intersects(vis)) drawClip(p, c, c.id == a.selectedClip());
    }

    // Ruler (pinned to the top)
    const int ry = scrollY;
    p.fillRect(QRectF(0, ry, width(), RULER_H), t.panel);
    p.setPen(t.border);
    p.drawLine(QPointF(0, ry + RULER_H - 0.5), QPointF(width(), ry + RULER_H - 0.5));
    QFont f = p.font();
    f.setPointSizeF(8);
    p.setFont(f);
    const int barStep = pxPerTick * TICKS_PER_BAR < 40 ? 4 : 1;
    for (int bar = 0; xOf(bar * TICKS_PER_BAR) < width(); bar += barStep) {
        const double x = xOf(bar * TICKS_PER_BAR);
        p.setPen(t.gridMajor);
        p.drawLine(QPointF(x, ry + RULER_H - 7), QPointF(x, ry + RULER_H));
        p.setPen(t.textDim);
        p.drawText(QPointF(x + 4, ry + 13), QString::number(bar + 1));
    }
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
        p.setPen(QPen(t.accent, 1.5));
        p.drawLine(QPointF(x, ry), QPointF(x, height()));
        QPolygonF tri;
        tri << QPointF(x - 5, ry) << QPointF(x + 5, ry) << QPointF(x, ry + 7);
        p.setBrush(t.accent);
        p.setPen(Qt::NoPen);
        p.drawPolygon(tri);
    }

    // Track headers (pinned to the left)
    const int hx = scrollX;
    for (const Row& row : m_rows)
        if (QRectF(hx, row.y, HEADER_W, row.h).intersects(vis)) drawHeader(p, row, hx);
    {
        const double bottom = m_rows.empty() ? RULER_H : m_rows.back().y + m_rows.back().h;
        p.fillRect(QRectF(hx, bottom, HEADER_W, height() - bottom), t.panel);
    }
    p.fillRect(QRectF(hx, ry, HEADER_W, RULER_H), t.panel);
    p.setPen(t.border);
    p.drawLine(QPointF(hx, ry + RULER_H - 0.5), QPointF(hx + HEADER_W, ry + RULER_H - 0.5));
    p.drawLine(QPointF(hx + HEADER_W - 0.5, ry), QPointF(hx + HEADER_W - 0.5, height()));
    if (m_rows.empty()) {
        p.setPen(t.textDim);
        p.drawText(QRectF(hx + HEADER_W + 20, ry + RULER_H + 20, 520, 60), Qt::AlignLeft | Qt::TextWordWrap,
                   QStringLiteral("No track yet. Use “+ Track” above, or drop sounds from the Browser here."));
    }
}

void ArrangementPanel::resizeEvent(QResizeEvent* e) {
    QWidget::resizeEvent(e);
    m_canvas->resize(m_canvas->sizeHint());
}

void ArrangementCanvas::splitClip(int clipId, int tick) {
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

void ArrangementCanvas::duplicateSelected(bool linked) {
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

void ArrangementCanvas::deleteSelected() {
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

void ArrangementCanvas::mousePressEvent(QMouseEvent* e) {
    setFocus();
    auto& a = App::get();
    const QPointF pt = e->position();
    m_pressPos = pt;
    m_changed = false;

    // Ruler: playhead (top) or loop section (bottom band, or Shift+drag)
    if (pt.y() < scrollY + RULER_H && pt.x() > scrollX + HEADER_W) {
        if (e->button() != Qt::LeftButton) return;
        const int tick = std::max(0, m_panel->snap(tickAt(pt.x())));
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
        if (rowIdx < 0) return;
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
        }
        return;
    }

    auto g = a.project().lock();
    Project& pr = a.project();
    bool nearRight = false;
    int id = clipAt(pt, &nearRight);
    const auto tool = m_panel->tool();
    if (e->button() != Qt::LeftButton) return;

    if (tool == ArrangementPanel::Tool::Eraser) {
        if (id < 0) return;
        pr.removeClip(id);
        g.unlock();
        a.notifyChanged(true);
        a.commit(QStringLiteral("Delete clip"));
        return;
    }
    if (tool == ArrangementPanel::Tool::Scissors) {
        if (id >= 0) {
            splitClip(id, m_panel->snap(tickAt(pt.x())));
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

void ArrangementCanvas::mouseMoveEvent(QMouseEvent* e) {
    auto& a = App::get();
    const QPointF pt = e->position();
    if (m_drag == Drag::None) {
        auto g = a.project().lock();
        bool nr = false;
        const int id = clipAt(pt, &nr);
        if (pt.y() < scrollY + RULER_H) setCursor(Qt::PointingHandCursor);
        else setCursor(id >= 0 ? (nr ? Qt::SizeHorCursor : (m_panel->tool() == ArrangementPanel::Tool::Scissors ? Qt::IBeamCursor : Qt::OpenHandCursor))
                               : Qt::ArrowCursor);
        return;
    }
    if (m_drag == Drag::Seek) {
        a.engine().setPosition(std::max(0, m_panel->snap(tickAt(pt.x()))));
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
        c->start = std::max(0, m_panel->snap(m_orig.start + dt + m_panel->snapTicks() / 2));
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
        const int end = m_panel->snap(m_orig.start + m_orig.length + dt + m_panel->snapTicks() / 2);
        c->length = std::max(m_panel->snapTicks(), end - c->start);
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

void ArrangementCanvas::mouseReleaseEvent(QMouseEvent*) {
    auto& a = App::get();
    if (m_changed) {
        a.notifyChanged(m_drag != Drag::AutoPoint && m_drag != Drag::Loop);
        a.commit(m_drag == Drag::Loop ? QStringLiteral("Loop section") : QStringLiteral("Arrangement"));
    }
    m_drag = Drag::None;
    m_changed = false;
    m_dragPoint = -1;
}

void ArrangementCanvas::mouseDoubleClickEvent(QMouseEvent* e) {
    auto& a = App::get();
    const QPointF pt = e->position();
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
    if (id >= 0 && type == ClipType::Notes) a.openPianoRoll(id);
}

void ArrangementCanvas::addAutomationLane(int trackId, const QPoint& globalPos) {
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

void ArrangementCanvas::contextMenuEvent(QContextMenuEvent* e) {
    auto& a = App::get();
    const QPointF pt = e->pos();
    if (pt.y() < scrollY + RULER_H) {
        QMenu m(this);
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
        m.exec(e->globalPos());
        return;
    }
    const int rowIdx = rowAt(pt.y());
    if (pt.x() < scrollX + HEADER_W) {
        if (rowIdx < 0) {
            QMenu m(this);
            fillAddTrackMenu(&m);
            m.exec(e->globalPos());
            return;
        }
        const int trackId = m_rows[size_t(rowIdx)].track;
        QMenu m(this);
        m.addAction(QStringLiteral("Add automation lane…"), this, [this, trackId, e] { addAutomationLane(trackId, e->globalPos()); });
        m.addAction(QStringLiteral("Track options…"), this, [trackId, e] { showTrackMenu(trackId, e->globalPos()); });
        m.exec(e->globalPos());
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
    QMenu m(this);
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
    m.exec(e->globalPos());
}

void ArrangementCanvas::dragEnterEvent(QDragEnterEvent* e) { if (e->mimeData()->hasUrls()) e->acceptProposedAction(); }
void ArrangementCanvas::dragMoveEvent(QDragMoveEvent* e) { if (e->mimeData()->hasUrls()) e->acceptProposedAction(); }

void ArrangementCanvas::dropEvent(QDropEvent* e) {
    auto& a = App::get();
    const QPointF pt = e->position();
    const int rowIdx = rowAt(pt.y());
    int start = std::max(0, m_panel->snap(tickAt(pt.x())));
    int targetTrack = 0;
    {
        auto g = a.project().lock();
        if (rowIdx >= 0) {
            const Track* t = a.project().track(m_rows[size_t(rowIdx)].track);
            if (t && t->kind == TrackKind::Audio && m_rows[size_t(rowIdx)].param.isEmpty()) targetTrack = t->id;
        }
    }
    int lastClip = 0;
    for (const QUrl& u : e->mimeData()->urls()) {
        const QString path = u.toLocalFile();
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
    e->acceptProposedAction();
}

void ArrangementCanvas::keyPressEvent(QKeyEvent* e) {
    if (e->key() == Qt::Key_Delete || e->key() == Qt::Key_Backspace) { deleteSelected(); return; }
    if ((e->modifiers() & Qt::ControlModifier) && e->key() == Qt::Key_D) {
        duplicateSelected(!(e->modifiers() & Qt::ShiftModifier));
        return;
    }
    QWidget::keyPressEvent(e);
}

// ===========================================================================
// Panel
// ===========================================================================
ArrangementPanel::ArrangementPanel(QWidget* parent) : QWidget(parent) {
    auto& a = App::get();
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    auto* barFrame = new QFrame(this);
    barFrame->setProperty("toolbar", true);
    auto* bar = new QHBoxLayout(barFrame);
    bar->setContentsMargins(8, 5, 8, 5);
    bar->setSpacing(4);
    auto* addBtn = new QToolButton(barFrame);
    addBtn->setText(QStringLiteral("Track"));
    addBtn->setIcon(Icons::get(Icons::Id::Plus));
    addBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    addBtn->setPopupMode(QToolButton::InstantPopup);
    auto* addMenu = new QMenu(addBtn);
    fillAddTrackMenu(addMenu);
    addBtn->setMenu(addMenu);
    bar->addWidget(addBtn);
    bar->addSpacing(10);
    m_tools = new QButtonGroup(this);
    auto mkTool = [&](Icons::Id icon, const QString& tip, Tool t) {
        auto* b = new QToolButton(barFrame);
        b->setIcon(Icons::get(icon));
        b->setToolTip(tip);
        b->setCheckable(true);
        b->setProperty("flat", true);
        m_tools->addButton(b, int(t));
        bar->addWidget(b);
        return b;
    };
    mkTool(Icons::Id::Pencil, QStringLiteral("Pencil: create, move and resize clips (Ctrl+drag: linked copy)"), Tool::Pencil)->setChecked(true);
    mkTool(Icons::Id::Scissors, QStringLiteral("Scissors: split a clip in two"), Tool::Scissors);
    mkTool(Icons::Id::Eraser, QStringLiteral("Eraser: delete clips"), Tool::Eraser);
    bar->addSpacing(10);
    auto* sl = new QLabel(QStringLiteral("Snap"), barFrame);
    sl->setProperty("dim", true);
    bar->addWidget(sl);
    m_snap = new QComboBox(barFrame);
    m_snap->addItem(QStringLiteral("Bar"), TICKS_PER_BAR);
    m_snap->addItem(QStringLiteral("Beat"), PPQ);
    m_snap->addItem(QStringLiteral("1/16"), TICKS_PER_STEP);
    m_snap->addItem(QStringLiteral("Off"), 1);
    bar->addWidget(m_snap);
    bar->addSpacing(10);
    m_loop = new QToolButton(barFrame);
    m_loop->setIcon(Icons::get(Icons::Id::Loop));
    m_loop->setText(QStringLiteral("Loop"));
    m_loop->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_loop->setCheckable(true);
    m_loop->setToolTip(QStringLiteral("Loop the section (drag in the lower part of the ruler to set it)"));
    bar->addWidget(m_loop);
    bar->addStretch(1);
    auto* zoomOut = new QToolButton(barFrame); zoomOut->setIcon(Icons::get(Icons::Id::ZoomOut)); zoomOut->setProperty("flat", true);
    auto* zoomIn = new QToolButton(barFrame); zoomIn->setIcon(Icons::get(Icons::Id::ZoomIn)); zoomIn->setProperty("flat", true);
    zoomOut->setToolTip(QStringLiteral("Zoom out"));
    zoomIn->setToolTip(QStringLiteral("Zoom in"));
    bar->addWidget(zoomOut);
    bar->addWidget(zoomIn);
    root->addWidget(barFrame);

    m_scroll = new QScrollArea(this);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_canvas = new ArrangementCanvas(this);
    m_scroll->setWidget(m_canvas);
    m_canvas->resize(m_canvas->sizeHint());
    root->addWidget(m_scroll, 1);

    connect(m_scroll->horizontalScrollBar(), &QScrollBar::valueChanged, this, [this](int v) { m_canvas->scrollX = v; m_canvas->update(); });
    connect(m_scroll->verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int v) { m_canvas->scrollY = v; m_canvas->update(); });
    auto zoom = [this](double f) {
        m_canvas->pxPerTick = std::clamp(m_canvas->pxPerTick * f, 0.02, 1.5);
        m_canvas->resize(m_canvas->sizeHint());
        m_canvas->update();
    };
    connect(zoomIn, &QToolButton::clicked, this, [zoom] { zoom(1.4); });
    connect(zoomOut, &QToolButton::clicked, this, [zoom] { zoom(1 / 1.4); });
    connect(m_loop, &QToolButton::toggled, this, [](bool on) {
        auto& a = App::get();
        { auto g = a.project().lock(); if (a.project().looping == on) return; a.project().looping = on; }
        emit a.projectChanged();
    });
    auto sync = [this] {
        auto& a = App::get();
        QSignalBlocker b(m_loop);
        auto g = a.project().lock();
        m_loop->setChecked(a.project().looping);
    };
    connect(&a, &App::projectChanged, this, sync);
    sync();
}

ArrangementPanel::Tool ArrangementPanel::tool() const { return Tool(m_tools->checkedId()); }
int ArrangementPanel::snapTicks() const { return std::max(1, m_snap->currentData().toInt()); }
int ArrangementPanel::snap(double tick) const { const int s = snapTicks(); return int(std::floor(tick / s)) * s; }

} // namespace halfstar
