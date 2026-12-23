#include "LfoItem.h"
#include "ui/Cursors.h"
#include "Hints.h"
#include "core/App.h"
#include "core/Automation.h"
#include "core/Modulation.h"
#include "ui/Theme.h"
#include "ui/widgets/Meter.h"

#include <QCursor>
#include <QMenu>
#include <QPainterPath>
#include <algorithm>
#include <cmath>

namespace halfstar {

using namespace modulation;

static bool samePoints(const std::vector<AutoPoint>& a, const std::vector<AutoPoint>& b) {
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](const AutoPoint& x, const AutoPoint& y) {
        return x.tick == y.tick && x.value == y.value && x.curve == y.curve && x.hold == y.hold;
    });
}

LfoItem::LfoItem(QQuickItem* parent) : CrispItem(parent) {
    setImplicitSize(150, 54);
    setAcceptedMouseButtons(Qt::LeftButton | Qt::RightButton);
    setAcceptHoverEvents(true);
    connect(&Theme::instance(), &Theme::changed, this, [this] { update(); });
    connect(&UiClock::instance(), &UiClock::tick, this, &LfoItem::tick);
}

void LfoItem::setLfo(int id) {
    if (id == m_shown.id) return;
    m_shown = {};
    m_shown.id = id;
    m_hover = m_grab = {};
    emit lfoChanged();
    tick();
}

bool LfoItem::drawn() const { return m_shown.values.size() >= LfoP::Count && int(m_shown.values[LfoP::Shape]) == int(LfoShape::Drawn); }

void LfoItem::tick() {
    if (!isVisible() || m_grab.part != Part::None) return;
    auto& a = App::get();
    Lfo now;
    {
        auto g = a.project().lock();
        for (const Lfo& l : a.project().lfos) if (l.id == m_shown.id) now = l;
    }
    if (now.id != m_shown.id) return;
    double at = -1;
    if (now.on && now.values.size() >= LfoP::Count && a.engine().isPlaying()) {
        const double turns = a.engine().positionTicks() / ((drawn() ? 1 : 2) * cycleTicks(int(now.values[LfoP::Rate]))) + (drawn() ? double(now.values[LfoP::Phase]) : 0.0);
        at = turns - std::floor(turns);
    }
    // Random shapes are other ones at each cycle: they are drawn again as the song goes
    if (now.values == m_shown.values && samePoints(now.points, m_shown.points) && at == m_at) return;
    const bool was = drawn();
    m_shown = now;
    m_at = at;
    if (drawn() != was) { m_hover = {}; emit drawnChanged(); }
    update();
}

// ---------------------------------------------------------------------------
// Picture
// ---------------------------------------------------------------------------
QRectF LfoItem::area() const { return QRectF(0, 0, width(), height()).adjusted(7, 7, -7, -7); }

QPointF LfoItem::pointOf(const AutoPoint& p) const {
    const QRectF in = area();
    return { in.left() + in.width() * p.tick / Lfo::SPAN, in.bottom() - in.height() * p.value };
}

QPointF LfoItem::bendOf(int i) const {
    const auto& p = m_shown.points;
    AutoPoint middle { (p[size_t(i)].tick + p[size_t(i) + 1].tick) / 2 };
    middle.value = automation::valueAt(p, middle.tick);
    return pointOf(middle);
}

void LfoItem::paint(QPainter* p) {
    const auto& t = Theme::c();
    p->setRenderHint(QPainter::Antialiasing);
    p->setPen(QPen(t.border, 1));
    p->setBrush(t.field);
    p->drawRoundedRect(QRectF(0, 0, width(), height()).adjusted(0.5, 0.5, -0.5, -0.5), 5, 5);
    if (m_shown.values.size() < LfoP::Count) return;
    const QRectF in = area();
    const bool hand = drawn();
    QPainterPath path;
    const int steps = std::max(2, int(in.width()) * 2);
    double dotY = 0;
    if (hand) {
        for (int i = 1; i < 16; ++i) crisp::vline(*p, in.left() + in.width() * i / 16, in.top(), in.bottom(), i % 4 ? t.gridMinor : t.gridMajor);
        const auto y = [&](double at) { return in.bottom() - in.height() * automation::valueAt(m_shown.points, at * Lfo::SPAN); };
        for (int i = 0; i <= steps; ++i) {
            const QPointF pt(in.left() + in.width() * i / steps, y(double(i) / steps));
            if (i) path.lineTo(pt); else path.moveTo(pt);
        }
        QPainterPath under = path;
        under.lineTo(in.bottomRight());
        under.lineTo(in.bottomLeft());
        QColor soft = t.accent;
        soft.setAlpha(36);
        p->fillPath(under, soft);
        dotY = m_at >= 0 ? y(m_at) : 0;
    } else {
        crisp::hline(*p, in.center().y(), in.left(), in.right(), t.border);
        const double span = 2 * cycleTicks(int(m_shown.values[LfoP::Rate]));
        const double first = m_at < 0 ? 0 : std::floor(App::get().engine().positionTicks() / span) * span;
        const auto y = [&](double at) { return in.center().y() - lfoOffset(m_shown, first + at * span) * in.height() / (int(m_shown.values[LfoP::Way]) ? 2 : 1); };
        for (int i = 0; i <= steps; ++i) {
            const QPointF pt(in.left() + in.width() * i / steps, y(std::min(double(i) / steps, 0.99999)));
            if (i) path.lineTo(pt); else path.moveTo(pt);
        }
        dotY = m_at >= 0 ? y(m_at) : 0;
    }
    p->setBrush(Qt::NoBrush);
    p->setPen(QPen(t.accent, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p->drawPath(path);
    if (hand) {
        const Hit shown = m_grab.part != Part::None ? m_grab : m_hover;
        for (int i = 0; i < int(m_shown.points.size()); ++i) {
            const bool on = shown.part == Part::Point && shown.index == i;
            p->setPen(QPen(t.accent, 1.4));
            p->setBrush(on ? t.accent : t.field);
            p->drawEllipse(pointOf(m_shown.points[size_t(i)]), on ? 4.0 : 3.0, on ? 4.0 : 3.0);
        }
        if (shown.part == Part::Bend && shown.index + 1 < int(m_shown.points.size())) {
            p->setPen(Qt::NoPen);
            p->setBrush(t.text);
            p->drawEllipse(bendOf(shown.index), 3, 3);
        }
    }
    if (m_at < 0) return;
    p->setPen(Qt::NoPen);
    p->setBrush(t.text);
    p->drawEllipse(QPointF(in.left() + in.width() * m_at, dotY), 3, 3);
}

// ---------------------------------------------------------------------------
// Drawing by hand
// ---------------------------------------------------------------------------
LfoItem::Hit LfoItem::hitAt(QPointF at) const {
    if (!drawn()) return {};
    const auto within = [&](QPointF p, double r) { return QPointF::dotProduct(p - at, p - at) <= r * r; };
    const auto& points = m_shown.points;
    for (int i = int(points.size()) - 1; i >= 0; --i) if (within(pointOf(points[size_t(i)]), 7)) return { Part::Point, i };
    for (int i = 0; i + 1 < int(points.size()); ++i)
        if (!points[size_t(i)].hold && points[size_t(i)].value != points[size_t(i) + 1].value && within(bendOf(i), 7)) return { Part::Bend, i };
    return {};
}

AutoPoint LfoItem::placeAt(QPointF at, bool free) const {
    const QRectF in = area();
    AutoPoint p { int(std::lround(std::clamp((at.x() - in.left()) / in.width(), 0.0, 1.0) * Lfo::SPAN)), float(std::clamp((in.bottom() - at.y()) / in.height(), 0.0, 1.0)) };
    constexpr int grid = Lfo::SPAN / 16;
    if (!free) {
        p.tick = (p.tick + grid / 2) / grid * grid;
        // The two ends and the middle hold the point
        for (const float level : { 0.f, 0.5f, 1.f }) if (std::abs(p.value - level) * in.height() < 4) p.value = level;
    }
    return p;
}

void LfoItem::write(bool commit, const QString& label) {
    auto& a = App::get();
    {
        auto g = a.project().lock();
        for (Lfo& l : a.project().lfos) if (l.id == m_shown.id) l.points = m_shown.points;
    }
    update();
    if (commit) a.commit(label);
}

void LfoItem::mousePressEvent(QMouseEvent* e) {
    Hints::instance()->leave(this);
    if (!drawn()) { if (e->button() == Qt::RightButton) showShapes(); return; }
    const Hit hit = hitAt(e->position());
    if (e->button() == Qt::RightButton) {
        if (hit.part == Part::Point) pointMenu(hit.index); else showShapes();
        return;
    }
    m_grab = hit;
    if (hit.part != Part::None) { update(); return; }
    // A new point, that keeps the steps of the line it is on
    auto& points = m_shown.points;
    AutoPoint added = placeAt(e->position(), e->modifiers() & Qt::ShiftModifier);
    added.tick = std::clamp(added.tick, 1, Lfo::SPAN - 1);
    const auto next = std::upper_bound(points.begin(), points.end(), added.tick, [](int t, const AutoPoint& p) { return t < p.tick; });
    if (next == points.begin() || next == points.end()) return;
    added.hold = (next - 1)->hold;
    m_grab = { Part::Point, int(next - points.begin()) };
    points.insert(next, added);
    write(false);
}

void LfoItem::mouseMoveEvent(QMouseEvent* e) {
    auto& points = m_shown.points;
    const int i = m_grab.index;
    if (m_grab.part == Part::Point && i < int(points.size())) {
        const AutoPoint to = placeAt(e->position(), e->modifiers() & Qt::ShiftModifier);
        AutoPoint& p = points[size_t(i)];
        // The ends stay at the ends, the others between their neighbours
        if (i > 0 && i + 1 < int(points.size())) p.tick = std::clamp(to.tick, points[size_t(i) - 1].tick, points[size_t(i) + 1].tick);
        p.value = to.value;
        write(false);
    } else if (m_grab.part == Part::Bend && i + 1 < int(points.size())) {
        AutoPoint& p = points[size_t(i)];
        const float from = p.value, to = points[size_t(i) + 1].value;
        const QRectF in = area();
        if (from != to) p.curve = automation::curveThrough((float((in.bottom() - e->position().y()) / in.height()) - from) / (to - from));
        write(false);
    }
}

void LfoItem::mouseReleaseEvent(QMouseEvent*) {
    if (m_grab.part == Part::None) return;
    m_grab = {};
    write(true, QStringLiteral("Draw LFO"));
}

void LfoItem::mouseDoubleClickEvent(QMouseEvent* e) {
    const Hit hit = hitAt(e->position());
    auto& points = m_shown.points;
    if (hit.part == Part::Bend) points[size_t(hit.index)].curve = 0;
    else if (hit.part == Part::Point && hit.index > 0 && hit.index + 1 < int(points.size())) points.erase(points.begin() + hit.index);
    else return;
    m_hover = {};
    write(true, QStringLiteral("Draw LFO"));
}

void LfoItem::hoverEnterEvent(QHoverEvent*) {
    Hints::instance()->enter(this, drawn() ? QStringLiteral("Movement\nClick to add a point, drag it, double-click to remove it. Drag the middle of a line to bend it. Shift: off the grid. Right-click: steps and ready-made movements")
                                           : QStringLiteral("Movement\nRight-click for ready-made movements, or choose “Drawn by hand” to draw your own"));
}

void LfoItem::hoverMoveEvent(QHoverEvent* e) {
    const Hit hit = hitAt(e->position());
    setCursor(cursors::of(hit.part == Part::Bend ? cursors::Kind::Bend : hit.part == Part::Point ? cursors::Kind::Point : drawn() ? cursors::Kind::Pencil : cursors::Kind::Arrow));
    if (hit.part != m_hover.part || hit.index != m_hover.index) { m_hover = hit; update(); }
}

void LfoItem::hoverLeaveEvent(QHoverEvent*) {
    Hints::instance()->leave(this);
    m_hover = {};
    update();
}

void LfoItem::pointMenu(int i) {
    QMenu m;
    auto& points = m_shown.points;
    const bool inside = i > 0 && i + 1 < int(points.size());
    QAction* step = nullptr;
    if (i + 1 < int(points.size())) {
        step = m.addAction(QStringLiteral("Stay until the next point"));
        step->setCheckable(true);
        step->setChecked(points[size_t(i)].hold);
    }
    QAction* remove = m.addAction(QStringLiteral("Delete the point"));
    remove->setEnabled(inside);
    const QAction* done = m.exec(QCursor::pos());
    if (!done || i >= int(points.size())) return;
    if (done == step) points[size_t(i)].hold = step->isChecked();
    else if (done == remove) points.erase(points.begin() + i);
    m_hover = {};
    write(true, QStringLiteral("Draw LFO"));
}

void LfoItem::showShapes() {
    QMenu m;
    for (const auto& s : drawnShapes()) m.addAction(s.name, this, [this, s] { useShape(s.points); });
    if (drawn()) {
        m.addSeparator();
        const auto change = [this](const QString& name, QMenu& menu, const std::function<void(std::vector<AutoPoint>&)>& fn) {
            menu.addAction(name, this, [this, fn] { auto points = m_shown.points; fn(points); useShape(points); });
        };
        change(QStringLiteral("Turn upside down"), m, [](auto& points) { for (auto& p : points) p.value = 1 - p.value; });
        change(QStringLiteral("Turn backwards"), m, [](auto& points) {
            std::vector<AutoPoint> out;
            for (size_t i = points.size(); i-- > 0;) {
                AutoPoint p { Lfo::SPAN - points[i].tick, points[i].value };
                // The line that led to this point now leaves from it
                if (i > 0) { p.curve = -points[i - 1].curve; p.hold = points[i - 1].hold; if (p.hold) p.value = points[i - 1].value; }
                out.push_back(p);
            }
            points = out;
        });
    }
    m.exec(QCursor::pos());
}

void LfoItem::useShape(const std::vector<AutoPoint>& points) {
    auto& a = App::get();
    {
        auto g = a.project().lock();
        for (Lfo& l : a.project().lfos) {
            if (l.id != m_shown.id || l.values.size() < LfoP::Count) continue;
            l.points = points;
            tidyPoints(l.points);
            l.values[LfoP::Shape] = float(LfoShape::Drawn);
        }
    }
    a.commit(QStringLiteral("Shape of an LFO"));
    emit a.projectChanged();
    tick();
}

} // namespace halfstar
