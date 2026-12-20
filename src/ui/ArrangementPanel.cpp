#include "ArrangementPanel.h"
#include "Icons.h"
#include "Theme.h"
#include "core/App.h"
#include "widgets/Meter.h"

#include <QButtonGroup>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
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
    connect(&a, &App::projectChanged, this, [this] { resize(sizeHint()); update(); });
    connect(&a, &App::patternChanged, this, qOverload<>(&QWidget::update));
    connect(&Theme::instance(), &Theme::changed, this, qOverload<>(&QWidget::update));
    connect(&UiClock::instance(), &UiClock::tick, this, [this] { if (App::get().engine().isPlaying()) update(); });
}

QSize ArrangementCanvas::sizeHint() const {
    auto& a = App::get();
    auto g = a.project().lock();
    int len = std::max(a.project().songLengthTicks() + 16 * TICKS_PER_BAR, 64 * TICKS_PER_BAR);
    return { int(xOf(len)), int(yOf(int(a.project().lanes.size()) + 1)) };
}

QRectF ArrangementCanvas::clipRect(const Clip& c) const {
    return QRectF(xOf(c.start), yOf(c.lane) + 2, std::max(4.0, c.length * pxPerTick), LANE_H - 4);
}

int ArrangementCanvas::sourceLengthTicks(const Clip& c) const {
    SamplePtr s = SampleCache::instance().get(c.audioPath);
    if (!s) return c.length;
    double bpm = (c.tempoSync && c.sourceBpm > 1) ? c.sourceBpm : App::get().project().bpm;
    return int(s->seconds() * bpm / 60.0 * PPQ);
}

int ArrangementCanvas::clipAt(const QPointF& pt, bool* nearRight) const {
    auto& p = App::get().project();
    for (int i = int(p.clips.size()) - 1; i >= 0; --i) {
        QRectF r = clipRect(p.clips[size_t(i)]);
        if (r.contains(pt)) {
            if (nearRight) *nearRight = pt.x() > r.right() - std::min(8.0, r.width() / 3);
            return p.clips[size_t(i)].id;
        }
    }
    return -1;
}

void ArrangementCanvas::drawClip(QPainter& p, const Clip& c, bool selected) {
    const auto& t = Theme::c();
    auto& pr = App::get().project();
    QRectF r = clipRect(c);
    QColor col;
    QString title;
    switch (c.type) {
    case ClipType::Pattern: {
        Pattern* pat = pr.pattern(c.patternId);
        col = pat ? pat->color : t.accent;
        title = pat ? pat->name : QStringLiteral("?");
        break;
    }
    case ClipType::Audio: col = QColor("#74c0fc"); title = QFileInfo(c.audioPath).completeBaseName(); break;
    case ClipType::Automation: col = t.accent2; title = c.paramName; break;
    }
    QColor body = col;
    body.setAlpha(t.dark ? 46 : 60);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(selected ? QPen(t.text, 1.2) : QPen(QColor(col.red(), col.green(), col.blue(), 110), 1));
    p.setBrush(body);
    p.drawRoundedRect(r.adjusted(0.5, 0.5, -0.5, -0.5), 3, 3);
    p.setRenderHint(QPainter::Antialiasing, false);
    QColor head = col;
    head.setAlpha(t.dark ? 90 : 110);
    p.fillRect(QRectF(r.left() + 1, r.top() + 1, r.width() - 2, 15), head);
    p.setPen(t.dark ? QColor("#f1f1f4") : QColor("#16171a"));
    QFont f = p.font(); f.setPointSizeF(7.5); f.setBold(false); f.setWeight(QFont::DemiBold); p.setFont(f);
    p.drawText(QRectF(r.left() + 5, r.top(), r.width() - 8, 16), Qt::AlignVCenter | Qt::AlignLeft,
               p.fontMetrics().elidedText(title, Qt::ElideRight, int(r.width() - 8)));

    QRectF inner(r.left() + 2, r.top() + 17, r.width() - 4, r.height() - 19);
    p.save();
    p.setClipRect(inner);
    if (c.type == ClipType::Pattern) {
        // Mini-aperçu des notes
        Pattern* pat = pr.pattern(c.patternId);
        if (pat) {
            int lo = 127, hi = 0;
            for (auto& [cid, list] : pat->notes) for (auto& n : list) { lo = std::min(lo, n.key); hi = std::max(hi, n.key); }
            if (hi < lo) { lo = 60; hi = 60; }
            const double range = std::max(6, hi - lo + 1);
            const int plen = std::max(1, pat->lengthTicks());
            p.setPen(Qt::NoPen);
            p.setBrush(t.dark ? col.lighter(125) : col.darker(130));
            for (int rep = 0; rep * plen < c.length + c.offset; ++rep)
                for (auto& [cid, list] : pat->notes)
                    for (auto& n : list) {
                        int st = rep * plen + n.start - c.offset;
                        if (st < 0 || st >= c.length) continue;
                        double y = inner.bottom() - (n.key - lo + 1) / range * inner.height();
                        p.drawRect(QRectF(xOf(c.start + st), y, std::max(1.5, n.length * pxPerTick - 1), 2.5));
                    }
        }
    } else if (c.type == ClipType::Audio) {
        SamplePtr s = SampleCache::instance().get(c.audioPath);
        if (s && !s->peaks.empty()) {
            const double srcLen = sourceLengthTicks(c);
            p.setPen(t.dark ? col.lighter(115) : col.darker(125));
            const double mid = inner.center().y(), h = inner.height() / 2;
            for (int x = int(inner.left()); x < int(inner.right()); ++x) {
                double tick = tickAt(x) - c.start + c.offset;
                if (tick < 0 || tick >= srcLen) continue;
                size_t idx = size_t(tick / srcLen * s->peaks.size());
                double v = s->peaks[std::min(idx, s->peaks.size() - 1)] * h * c.gain;
                p.drawLine(QPointF(x, mid - v), QPointF(x, mid + v));
            }
        }
    } else {
        // Courbe d'automation
        p.setRenderHint(QPainter::Antialiasing);
        QPainterPath path;
        for (size_t i = 0; i < c.points.size(); ++i) {
            QPointF pt(xOf(c.start + c.points[i].tick - c.offset), inner.bottom() - c.points[i].value * inner.height());
            if (i == 0) path.moveTo(pt); else path.lineTo(pt);
        }
        p.setPen(QPen(col.lighter(130), 2));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
        p.setBrush(t.text);
        p.setPen(Qt::NoPen);
        for (auto& pt : c.points)
            p.drawEllipse(QPointF(xOf(c.start + pt.tick - c.offset), inner.bottom() - pt.value * inner.height()), 3.5, 3.5);
        p.setRenderHint(QPainter::Antialiasing, false);
    }
    p.restore();
}

void ArrangementCanvas::paintEvent(QPaintEvent* ev) {
    const auto& t = Theme::c();
    auto& a = App::get();
    QPainter p(this);
    const QRect vis = ev->rect();
    auto g = a.project().lock();
    Project& pr = a.project();

    p.fillRect(vis, t.panel);
    // Pistes
    for (int l = 0; l < int(pr.lanes.size()); ++l) {
        QRectF r(HEADER_W, yOf(l), width() - HEADER_W, LANE_H);
        if (!r.intersects(vis)) continue;
        p.fillRect(r, t.panel);
        if (pr.lanes[size_t(l)].muted) p.fillRect(r, QColor(0, 0, 0, 60));
        p.setPen(t.border);
        p.drawLine(r.bottomLeft(), r.bottomRight());
    }
    // Grille
    for (int tick = 0; xOf(tick) < width(); tick += PPQ) {
        double x = xOf(tick);
        if (x < vis.left() - 1 || x > vis.right() + 1) continue;
        p.setPen(tick % TICKS_PER_BAR == 0 ? t.gridMajor : t.gridMinor);
        if (tick % TICKS_PER_BAR != 0 && pxPerTick < 0.08) continue;
        p.drawLine(QPointF(x, RULER_H), QPointF(x, height()));
    }
    // Boucle
    if (pr.loopEnd > pr.loopStart)
        p.fillRect(QRectF(xOf(pr.loopStart), RULER_H, (pr.loopEnd - pr.loopStart) * pxPerTick, height()),
                   QColor(t.accent.red(), t.accent.green(), t.accent.blue(), 18));
    // Clips
    for (auto& c : pr.clips) {
        QRectF r = clipRect(c);
        if (r.intersects(vis)) drawClip(p, c, c.id == m_selected);
    }

    // Règle (collée en haut)
    const int ry = scrollY;
    p.fillRect(QRectF(0, ry, width(), RULER_H), t.window);
    QFont f = p.font(); f.setPointSizeF(8); p.setFont(f);
    const int barStep = pxPerTick * TICKS_PER_BAR < 40 ? 4 : 1;
    for (int bar = 0; xOf(bar * TICKS_PER_BAR) < width(); bar += barStep) {
        double x = xOf(bar * TICKS_PER_BAR);
        p.setPen(t.gridMajor);
        p.drawLine(QPointF(x, ry + RULER_H - 8), QPointF(x, ry + RULER_H));
        p.setPen(t.textDim);
        p.drawText(QPointF(x + 3, ry + 16), QString::number(bar + 1));
    }
    if (pr.loopEnd > pr.loopStart)
        p.fillRect(QRectF(xOf(pr.loopStart), ry + RULER_H - 4, (pr.loopEnd - pr.loopStart) * pxPerTick, 4), t.accent);

    // Tête de lecture
    if (pr.songMode) {
        double x = xOf(a.engine().positionTicks());
        p.setPen(QPen(t.accent, 2));
        p.drawLine(QPointF(x, ry), QPointF(x, height()));
        QPolygonF tri; tri << QPointF(x - 6, ry) << QPointF(x + 6, ry) << QPointF(x, ry + 8);
        p.setBrush(t.accent); p.setPen(Qt::NoPen);
        p.drawPolygon(tri);
    }

    // En-têtes de pistes (collés à gauche)
    const int hx = scrollX;
    for (int l = 0; l < int(pr.lanes.size()); ++l) {
        QRectF r(hx, yOf(l), HEADER_W, LANE_H);
        if (!r.intersects(vis)) continue;
        const Lane& lane = pr.lanes[size_t(l)];
        p.fillRect(r, t.window);
        p.fillRect(QRectF(hx, r.top() + 1, 3, LANE_H - 1), lane.color);
        p.setPen(t.border);
        p.drawLine(r.bottomLeft(), r.bottomRight());
        p.setPen(lane.muted ? t.textDim : t.text);
        QFont bf = p.font(); bf.setPointSizeF(9); bf.setBold(true); p.setFont(bf);
        p.drawText(r.adjusted(12, 6, -28, -LANE_H / 2), Qt::AlignLeft | Qt::AlignVCenter,
                   p.fontMetrics().elidedText(lane.name, Qt::ElideRight, HEADER_W - 40));
        bf.setBold(false); bf.setPointSizeF(7.5); p.setFont(bf);
        p.setPen(t.textDim);
        p.drawText(r.adjusted(12, LANE_H / 2, -6, -4), Qt::AlignLeft | Qt::AlignVCenter,
                   lane.mixerTrack == 0 ? QStringLiteral("→ Master") : QStringLiteral("→ Piste %1").arg(lane.mixerTrack));
        // bouton muet
        QRectF mb(hx + HEADER_W - 26, r.top() + 6, 18, 16);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(lane.muted ? t.accent : t.border, 1));
        p.setBrush(lane.muted ? QColor(t.accent.red(), t.accent.green(), t.accent.blue(), 45) : t.raised);
        p.drawRoundedRect(mb, 3, 3);
        p.setPen(lane.muted ? t.accent : t.textDim);
        QFont mf = p.font(); mf.setPointSizeF(7); mf.setBold(true); p.setFont(mf);
        p.drawText(mb, Qt::AlignCenter, QStringLiteral("M"));
        p.setRenderHint(QPainter::Antialiasing, false);
    }
    p.fillRect(QRectF(hx, ry, HEADER_W, RULER_H), t.window);
    p.setPen(t.border);
    p.drawLine(QPointF(hx + HEADER_W, ry), QPointF(hx + HEADER_W, height()));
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

void ArrangementCanvas::mousePressEvent(QMouseEvent* e) {
    setFocus();
    auto& a = App::get();
    const QPointF pt = e->position();
    m_pressPos = pt;
    m_changed = false;

    // Règle : déplacer la tête de lecture (et passer en mode Morceau)
    if (pt.y() < scrollY + RULER_H && pt.x() > scrollX + HEADER_W) {
        {
            auto g = a.project().lock();
            if (e->button() == Qt::RightButton) { a.project().loopStart = a.project().loopEnd = 0; }
            a.project().songMode = true;
        }
        m_drag = e->button() == Qt::LeftButton ? Drag::Seek : Drag::None;
        a.engine().setPosition(std::max(0, m_panel->snap(tickAt(pt.x()))));
        emit a.projectChanged();
        return;
    }
    // En-tête de piste
    if (pt.x() < scrollX + HEADER_W) {
        int lane = laneAt(pt.y());
        auto g = a.project().lock();
        if (lane < 0 || lane >= int(a.project().lanes.size())) return;
        if (pt.x() > scrollX + HEADER_W - 30 && pt.y() - yOf(lane) < 26) {
            a.project().lanes[size_t(lane)].muted = !a.project().lanes[size_t(lane)].muted;
            g.unlock();
            update();
            a.commit(QStringLiteral("Piste muette"));
        }
        return;
    }

    auto g = a.project().lock();
    Project& pr = a.project();
    bool nearRight = false;
    int id = clipAt(pt, &nearRight);
    const auto tool = m_panel->tool();

    if (e->button() == Qt::RightButton || (tool == ArrangementPanel::Tool::Eraser && id >= 0)) {
        if (id < 0) return;
        Clip* c = pr.clip(id);
        // Clic droit sur un point d'automation : supprime le point
        if (c && c->type == ClipType::Automation && e->button() == Qt::RightButton) {
            QRectF r = clipRect(*c);
            for (size_t i = 0; i < c->points.size(); ++i) {
                QPointF pp(xOf(c->start + c->points[i].tick - c->offset), r.bottom() - 2 - c->points[i].value * (r.height() - 19));
                if (QLineF(pp, pt).length() < 8 && c->points.size() > 1) {
                    c->points.erase(c->points.begin() + long(i));
                    g.unlock();
                    update();
                    a.commit(QStringLiteral("Supprimer un point"));
                    return;
                }
            }
        }
        pr.clips.erase(std::remove_if(pr.clips.begin(), pr.clips.end(), [id](const Clip& c) { return c.id == id; }), pr.clips.end());
        g.unlock();
        a.notifyChanged(false);
        a.commit(QStringLiteral("Supprimer le clip"));
        return;
    }
    if (e->button() != Qt::LeftButton) return;

    if (tool == ArrangementPanel::Tool::Scissors) {
        if (id >= 0) {
            splitClip(id, m_panel->snap(tickAt(pt.x())));
            g.unlock();
            a.notifyChanged(true);
            a.commit(QStringLiteral("Couper le clip"));
        }
        return;
    }

    if (id < 0) {
        // Pose du pattern courant
        int lane = laneAt(pt.y());
        if (lane < 0 || lane >= int(pr.lanes.size())) return;
        Pattern* pat = pr.pattern(a.currentPattern());
        if (!pat) return;
        Clip c;
        c.id = pr.newId();
        c.type = ClipType::Pattern;
        c.patternId = pat->id;
        c.lane = lane;
        c.start = std::max(0, m_panel->snap(tickAt(pt.x())));
        c.length = std::max(TICKS_PER_BAR, ((pat->lengthTicks() + TICKS_PER_BAR - 1) / TICKS_PER_BAR) * TICKS_PER_BAR);
        pr.clips.push_back(c);
        id = c.id;
        m_changed = true;
    }
    Clip* c = pr.clip(id);
    m_selected = id;
    m_dragClip = id;
    m_orig = *c;

    // Automation : clic dans le corps = ajouter / déplacer un point
    QRectF r = clipRect(*c);
    if (c->type == ClipType::Automation && pt.y() > r.top() + 16 && !nearRight) {
        const double inH = r.height() - 19;
        int best = -1;
        for (size_t i = 0; i < c->points.size(); ++i) {
            QPointF pp(xOf(c->start + c->points[i].tick - c->offset), r.bottom() - 2 - c->points[i].value * inH);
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
        update();
        return;
    }
    m_drag = nearRight ? Drag::Resize : Drag::Move;
    if (c->type == ClipType::Pattern) {
        int pid = c->patternId;
        g.unlock();
        App::get().setCurrentPattern(pid);
    }
    update();
}

void ArrangementCanvas::mouseMoveEvent(QMouseEvent* e) {
    auto& a = App::get();
    const QPointF pt = e->position();
    if (m_drag == Drag::None) {
        auto g = a.project().lock();
        bool nr = false;
        int id = clipAt(pt, &nr);
        setCursor(id >= 0 ? (nr ? Qt::SizeHorCursor : (m_panel->tool() == ArrangementPanel::Tool::Scissors ? Qt::IBeamCursor : Qt::SizeAllCursor))
                          : Qt::ArrowCursor);
        return;
    }
    if (m_drag == Drag::Seek) {
        a.engine().setPosition(std::max(0, m_panel->snap(tickAt(pt.x()))));
        update();
        return;
    }
    auto g = a.project().lock();
    Clip* c = a.project().clip(m_dragClip);
    if (!c) return;
    const int dt = int(tickAt(pt.x()) - tickAt(m_pressPos.x()));
    if (m_drag == Drag::Move) {
        c->start = std::max(0, m_panel->snap(m_orig.start + dt + m_panel->snapTicks() / 2));
        c->lane = std::clamp(m_orig.lane + (laneAt(pt.y()) - laneAt(m_pressPos.y())), 0, int(a.project().lanes.size()) - 1);
    } else if (m_drag == Drag::Resize) {
        int end = m_panel->snap(m_orig.start + m_orig.length + dt + m_panel->snapTicks() / 2);
        c->length = std::max(m_panel->snapTicks(), end - c->start);
    } else if (m_drag == Drag::AutoPoint && m_dragPoint >= 0 && m_dragPoint < int(c->points.size())) {
        QRectF r = clipRect(*c);
        auto& ap = c->points[size_t(m_dragPoint)];
        int lo = m_dragPoint > 0 ? c->points[size_t(m_dragPoint - 1)].tick : 0;
        int hi = m_dragPoint + 1 < int(c->points.size()) ? c->points[size_t(m_dragPoint + 1)].tick : c->length + c->offset;
        ap.tick = std::clamp(int(tickAt(pt.x())) - c->start + c->offset, lo, hi);
        ap.value = float(std::clamp((r.bottom() - 2 - pt.y()) / (r.height() - 19), 0.0, 1.0));
    }
    m_changed = true;
    update();
}

void ArrangementCanvas::mouseReleaseEvent(QMouseEvent*) {
    auto& a = App::get();
    if (m_changed) {
        a.notifyChanged(m_drag != Drag::AutoPoint);
        a.commit(QStringLiteral("Arrangement"));
    }
    m_drag = Drag::None;
    m_changed = false;
    m_dragPoint = -1;
}

void ArrangementCanvas::mouseDoubleClickEvent(QMouseEvent* e) {
    auto& a = App::get();
    const QPointF pt = e->position();
    if (pt.x() < scrollX + HEADER_W) {
        int lane = laneAt(pt.y());
        QString cur;
        {
            auto g = a.project().lock();
            if (lane < 0 || lane >= int(a.project().lanes.size())) return;
            cur = a.project().lanes[size_t(lane)].name;
        }
        bool ok;
        QString n = QInputDialog::getText(this, QStringLiteral("Renommer la piste"), QStringLiteral("Nom :"), QLineEdit::Normal, cur, &ok);
        if (!ok || n.isEmpty()) return;
        { auto g = a.project().lock(); a.project().lanes[size_t(lane)].name = n; }
        update();
        a.commit(QStringLiteral("Renommer la piste"));
    }
}

void ArrangementCanvas::contextMenuEvent(QContextMenuEvent* e) {
    auto& a = App::get();
    if (e->pos().x() >= scrollX + HEADER_W) return; // le clic droit dans la zone sert à effacer
    int lane = laneAt(e->pos().y());
    {
        auto g = a.project().lock();
        if (lane < 0 || lane >= int(a.project().lanes.size())) return;
    }
    QMenu m(this);
    m.addAction(QStringLiteral("Renommer…"), this, [this, e] { QMouseEvent fake(QEvent::MouseButtonDblClick, e->pos(), e->globalPos(), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier); mouseDoubleClickEvent(&fake); });
    auto* route = m.addMenu(QStringLiteral("Envoyer les clips audio vers"));
    {
        auto g = a.project().lock();
        for (int t = 0; t < int(a.project().mixer.size()); ++t) {
            QAction* act = route->addAction(t == 0 ? QStringLiteral("Master") : QStringLiteral("%1 · %2").arg(t).arg(a.project().mixer[size_t(t)].name));
            act->setCheckable(true);
            act->setChecked(a.project().lanes[size_t(lane)].mixerTrack == t);
            connect(act, &QAction::triggered, this, [lane, t] {
                auto& a = App::get();
                { auto g = a.project().lock(); a.project().lanes[size_t(lane)].mixerTrack = t; }
                emit a.projectChanged();
                a.commit(QStringLiteral("Routage de piste"));
            });
        }
    }
    m.addAction(QStringLiteral("Ajouter une piste"), this, [] {
        auto& a = App::get();
        {
            auto g = a.project().lock();
            Lane l;
            l.name = QStringLiteral("Piste %1").arg(a.project().lanes.size() + 1);
            l.color = Project::paletteColor(int(a.project().lanes.size()));
            a.project().lanes.push_back(l);
        }
        emit a.projectChanged();
        a.commit(QStringLiteral("Ajouter une piste"));
    });
    m.exec(e->globalPos());
}

void ArrangementCanvas::dragEnterEvent(QDragEnterEvent* e) { if (e->mimeData()->hasUrls()) e->acceptProposedAction(); }
void ArrangementCanvas::dragMoveEvent(QDragMoveEvent* e) { if (e->mimeData()->hasUrls()) e->acceptProposedAction(); }

void ArrangementCanvas::dropEvent(QDropEvent* e) {
    auto& a = App::get();
    const QPointF pt = e->position();
    int lane = std::max(0, laneAt(pt.y()));
    int start = std::max(0, m_panel->snap(tickAt(pt.x())));
    for (const QUrl& u : e->mimeData()->urls()) {
        const QString path = u.toLocalFile();
        QString err;
        SamplePtr s = SampleCache::instance().get(path, &err);
        if (!s) { emit a.statusMessage(err); continue; }
        auto g = a.project().lock();
        Project& pr = a.project();
        while (lane >= int(pr.lanes.size())) {
            Lane l; l.name = QStringLiteral("Piste %1").arg(pr.lanes.size() + 1); l.color = Project::paletteColor(int(pr.lanes.size()));
            pr.lanes.push_back(l);
        }
        Clip c;
        c.id = pr.newId();
        c.type = ClipType::Audio;
        c.lane = lane;
        c.start = start;
        c.audioPath = path;
        const double secs = s->seconds();
        c.sourceBpm = SampleCache::guessBpm(path, secs, pr.bpm);
        c.tempoSync = c.sourceBpm > 0 && secs > 1.0; // les boucles suivent le tempo, les one-shots non
        const double bpm = c.tempoSync ? c.sourceBpm : pr.bpm;
        c.length = std::max(TICKS_PER_STEP, int(secs * bpm / 60.0 * PPQ));
        if (c.tempoSync) c.length = std::max(TICKS_PER_BAR, int(std::round(double(c.length) / TICKS_PER_BAR)) * TICKS_PER_BAR);
        if (pr.lanes[size_t(lane)].mixerTrack == 0) {
            int t = pr.firstFreeMixerTrack();
            pr.lanes[size_t(lane)].mixerTrack = t;
            pr.mixer[size_t(t)].name = QFileInfo(path).completeBaseName().left(16);
        }
        pr.clips.push_back(c);
        pr.songMode = true;
        ++lane;
    }
    a.notifyChanged(true);
    a.commit(QStringLiteral("Ajouter un clip audio"));
    e->acceptProposedAction();
}

void ArrangementCanvas::keyPressEvent(QKeyEvent* e) {
    auto& a = App::get();
    if ((e->key() == Qt::Key_Delete || e->key() == Qt::Key_Backspace) && m_selected >= 0) {
        {
            auto g = a.project().lock();
            auto& cl = a.project().clips;
            cl.erase(std::remove_if(cl.begin(), cl.end(), [this](const Clip& c) { return c.id == m_selected; }), cl.end());
        }
        m_selected = -1;
        a.notifyChanged(false);
        a.commit(QStringLiteral("Supprimer le clip"));
        return;
    }
    if ((e->modifiers() & Qt::ControlModifier) && e->key() == Qt::Key_D && m_selected >= 0) {
        {
            auto g = a.project().lock();
            Clip* c = a.project().clip(m_selected);
            if (!c) return;
            Clip copy = *c;
            copy.id = a.project().newId();
            copy.start = c->start + c->length;
            a.project().clips.push_back(copy);
            m_selected = copy.id;
        }
        a.notifyChanged(true);
        a.commit(QStringLiteral("Dupliquer le clip"));
        return;
    }
    QWidget::keyPressEvent(e);
}

// ===========================================================================
// Panneau
// ===========================================================================
ArrangementPanel::ArrangementPanel(QWidget* parent) : QWidget(parent) {
    auto& a = App::get();
    auto* root = new QHBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);
    root->setSpacing(8);

    // Colonne gauche : patterns à peindre
    auto* left = new QVBoxLayout;
    auto* lt = new QLabel(QStringLiteral("PATTERNS"), this);
    lt->setProperty("section", true);
    left->addWidget(lt);
    m_patterns = new QListWidget(this);
    m_patterns->setFixedWidth(160);
    m_patterns->setToolTip(QStringLiteral("Choisis un pattern, puis clique dans une piste pour le poser"));
    left->addWidget(m_patterns, 1);
    auto* hint = new QLabel(QStringLiteral("Glisse un son du Navigateur ici pour créer un clip audio"), this);
    hint->setProperty("dim", true);
    hint->setWordWrap(true);
    hint->setFixedWidth(160);
    left->addWidget(hint);
    root->addLayout(left);

    auto* right = new QVBoxLayout;
    auto* bar = new QHBoxLayout;
    m_tools = new QButtonGroup(this);
    auto mkTool = [&](Icons::Id icon, const QString& tip, Tool t) {
        auto* b = new QToolButton(this);
        b->setIcon(Icons::get(icon));
        b->setIconSize(QSize(16, 16));
        b->setFixedSize(30, 26);
        b->setToolTip(tip);
        b->setCheckable(true);
        m_tools->addButton(b, int(t));
        bar->addWidget(b);
        return b;
    };
    mkTool(Icons::Id::Pencil, QStringLiteral("Crayon : poser, déplacer et allonger des clips"), Tool::Pencil)->setChecked(true);
    mkTool(Icons::Id::Scissors, QStringLiteral("Ciseaux : couper un clip en deux"), Tool::Scissors);
    mkTool(Icons::Id::Eraser, QStringLiteral("Gomme : supprimer des clips (le clic droit marche aussi)"), Tool::Eraser);
    bar->addSpacing(12);
    auto* sl = new QLabel(QStringLiteral("Aimant"), this);
    sl->setProperty("dim", true);
    bar->addWidget(sl);
    m_snap = new QComboBox(this);
    m_snap->addItem(QStringLiteral("Mesure"), TICKS_PER_BAR);
    m_snap->addItem(QStringLiteral("Temps"), PPQ);
    m_snap->addItem(QStringLiteral("Pas (1/16)"), TICKS_PER_STEP);
    m_snap->addItem(QStringLiteral("Libre"), 1);
    bar->addWidget(m_snap);
    bar->addStretch(1);
    auto* loopBtn = new QPushButton(Icons::get(Icons::Id::Loop), QStringLiteral("Boucler la sélection"), this);
    loopBtn->setToolTip(QStringLiteral("Boucle la lecture sur le clip sélectionné (clic droit sur la règle pour enlever la boucle)"));
    bar->addWidget(loopBtn);
    auto* zoomOut = new QToolButton(this); zoomOut->setIcon(Icons::get(Icons::Id::ZoomOut)); zoomOut->setProperty("flat", true);
    auto* zoomIn = new QToolButton(this); zoomIn->setIcon(Icons::get(Icons::Id::ZoomIn)); zoomIn->setProperty("flat", true);
    zoomOut->setToolTip(QStringLiteral("Dézoomer")); zoomIn->setToolTip(QStringLiteral("Zoomer"));
    bar->addWidget(zoomOut);
    bar->addWidget(zoomIn);
    right->addLayout(bar);

    m_scroll = new QScrollArea(this);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_canvas = new ArrangementCanvas(this);
    m_scroll->setWidget(m_canvas);
    m_canvas->resize(m_canvas->sizeHint());
    right->addWidget(m_scroll, 1);
    auto* help = new QLabel(QStringLiteral("Clic : poser le pattern choisi · Glisser : déplacer · Bord droit : allonger · Clic droit : supprimer · "
                                           "Règle : position de lecture · Ctrl+D : dupliquer · Automation : clic pour ajouter un point"), this);
    help->setProperty("dim", true);
    right->addWidget(help);
    root->addLayout(right, 1);

    connect(m_scroll->horizontalScrollBar(), &QScrollBar::valueChanged, this, [this](int v) { m_canvas->scrollX = v; m_canvas->update(); });
    connect(m_scroll->verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int v) { m_canvas->scrollY = v; m_canvas->update(); });
    auto zoom = [this](double f) {
        m_canvas->pxPerTick = std::clamp(m_canvas->pxPerTick * f, 0.02, 1.5);
        m_canvas->resize(m_canvas->sizeHint());
        m_canvas->update();
    };
    connect(zoomIn, &QToolButton::clicked, this, [zoom] { zoom(1.4); });
    connect(zoomOut, &QToolButton::clicked, this, [zoom] { zoom(1 / 1.4); });
    connect(m_patterns, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row < 0) return;
        App::get().setCurrentPattern(m_patterns->item(row)->data(Qt::UserRole).toInt());
    });
    connect(loopBtn, &QPushButton::clicked, this, [this] {
        auto& a = App::get();
        {
            auto g = a.project().lock();
            Clip* c = a.project().clip(m_canvas->selectedClip());
            if (!c) { emit a.statusMessage(QStringLiteral("Sélectionne d'abord un clip dans l'Arrangement.")); return; }
            a.project().loopStart = c->start;
            a.project().loopEnd = c->start + c->length;
            a.project().songMode = true;
        }
        a.engine().setPosition(a.project().loopStart);
        emit a.projectChanged();
        a.commit(QStringLiteral("Boucle"));
    });
    connect(&a, &App::projectChanged, this, &ArrangementPanel::rebuildPatternList);
    connect(&a, &App::patternChanged, this, &ArrangementPanel::rebuildPatternList);
    rebuildPatternList();
}

ArrangementPanel::Tool ArrangementPanel::tool() const { return Tool(m_tools->checkedId()); }
int ArrangementPanel::snapTicks() const { return std::max(1, m_snap->currentData().toInt()); }
int ArrangementPanel::snap(double tick) const { int s = snapTicks(); return int(std::floor(tick / s)) * s; }

void ArrangementPanel::rebuildPatternList() {
    auto& a = App::get();
    QSignalBlocker b(m_patterns);
    m_patterns->clear();
    auto g = a.project().lock();
    for (auto& p : a.project().patterns) {
        auto* it = new QListWidgetItem(p.name);
        QPixmap px(12, 12);
        px.fill(p.color);
        it->setIcon(QIcon(px));
        it->setData(Qt::UserRole, p.id);
        m_patterns->addItem(it);
        if (p.id == a.currentPattern()) m_patterns->setCurrentItem(it);
    }
}

} // namespace halfstar
