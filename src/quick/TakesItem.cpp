#include "TakesItem.h"
#include "ui/Cursors.h"
#include "ArrangementStyle.h"
#include "Hints.h"
#include "audio/AudioEngine.h"
#include "core/App.h"
#include "core/Sampling.h"
#include "ui/widgets/Meter.h"

#include <QCursor>
#include <QKeyEvent>
#include <QMenu>
#include <QMouseEvent>
#include <algorithm>
#include <cmath>
#include <map>

namespace halfstar {

static constexpr double kNear = 5;      // pixels

TakesItem::TakesItem(QQuickItem* parent) : CrispItem(parent) {
    setAcceptedMouseButtons(Qt::LeftButton | Qt::RightButton);
    setAcceptHoverEvents(true);
    setActiveFocusOnTab(true);
    auto& a = App::get();
    connect(&Theme::instance(), &Theme::changed, this, [this] { update(); });
    connect(&a, &App::projectChanged, this, &TakesItem::refresh);
    connect(&a, &App::clipSelected, this, &TakesItem::refresh);
    connect(&UiClock::instance(), &UiClock::tick, this, &TakesItem::tick);
    refresh();
}

void TakesItem::refresh() {
    auto& a = App::get();
    const int from = m_passage.from, to = m_passage.to;
    {
        auto g = a.project().lock();
        m_clip = 0;
        m_passage = {};
        for (const int id : a.selectedClips()) {
            takes::Passage found = takes::passage(a.project(), id);
            if (found.parts.empty()) continue;
            m_passage = std::move(found);
            m_clip = id;
            m_passage.count = std::min(m_passage.count, 100);       // a picture has its limits
            m_shown = *a.project().clip(id);
            const Track* t = a.project().track(m_shown.track);
            m_color = m_shown.color.isValid() ? m_shown.color : t ? t->color : QColor();
            break;
        }
    }
    m_drag = Drag::None;
    if (m_passage.from != from || m_passage.to != to) { m_from = 0; m_to = 1; emit viewChanged(); }
    setImplicitHeight(TOP_H + m_passage.count * ROW_H + 3);
    update();
}

void TakesItem::tick() {
    if (!isVisible()) return;
    const double at = App::get().engine().shownTicks();
    const double x = m_clip && at >= m_passage.from && at <= m_passage.to ? std::round(xOf(at)) : -1;
    if (x != m_head) { m_head = x; update(); }
}

double TakesItem::xOf(double tick) const {
    const QRectF r = row(0);
    const double place = (tick - m_passage.from) / std::max(1, m_passage.to - m_passage.from);
    return r.left() + (place - m_from) / (m_to - m_from) * r.width();
}
double TakesItem::tickAt(double x) const {
    const QRectF r = row(0);
    return m_passage.from + (m_from + (x - r.left()) / r.width() * (m_to - m_from)) * (m_passage.to - m_passage.from);
}
int TakesItem::takeAt(double y) const {
    const int t = int(std::floor((y - TOP_H) / ROW_H));
    return t >= 0 && t < m_passage.count ? t : -1;
}
int TakesItem::jointAt(const QPointF& at) const {
    const int take = takeAt(at.y());
    for (size_t i = 0; i + 1 < m_passage.parts.size(); ++i) {
        const takes::Part &a = m_passage.parts[i], &b = m_passage.parts[i + 1];
        if (a.to == b.from && a.take != b.take && (take == a.take || take == b.take) && std::abs(xOf(a.to) - at.x()) <= kNear) return int(i);
    }
    return -1;
}
int TakesItem::magnet(double tick, int except) const {
    tick = std::clamp(tick, double(m_passage.from), double(m_passage.to));
    int best = int(std::lround(tick));
    double closest = kNear;
    const auto pull = [&](int to) { if (const double d = std::abs(xOf(to) - xOf(tick)); d < closest) { closest = d; best = to; } };
    pull(m_passage.from);
    pull(m_passage.to);
    for (size_t i = 0; i + 1 < m_passage.parts.size(); ++i) if (int(i) != except) pull(m_passage.parts[i].to);
    return best;
}
std::pair<int, int> TakesItem::painted() const { return std::minmax(m_anchor, m_now); }

// ---------------------------------------------------------------------------
// Picture
// ---------------------------------------------------------------------------
void TakesItem::paint(QPainter* pp) {
    if (!m_clip) return;
    QPainter& p = *pp;
    const auto& t = Theme::c();
    const ArrangementStyle style = ArrangementStyle::current();
    const auto lit = style.clip(m_color.isValid() ? m_color : t.accent, false);
    const QRectF all = row(0);
    const double px = all.width() / std::max(1.0, (m_to - m_from) * (m_passage.to - m_passage.from));
    double tempo, bar;
    int firstBar;
    {
        auto g = App::get().project().lock();
        const Project& pr = App::get().project();
        tempo = pr.tempoAt(m_shown.start);
        bar = pr.meter.barTicks();
        firstBar = int(m_passage.from / bar);
    }

    // The bars of the song
    p.setFont(Theme::uiFont(7.5));
    const int step = std::max(1, int(std::ceil(34 / (bar * px))));
    std::vector<double> bars;
    for (int b = firstBar; b * bar < m_passage.to; ++b) {
        const double x = xOf(b * bar);
        if (x < all.left() - 0.5 || x > all.right() || b % step) continue;
        bars.push_back(x);
        p.setPen(style.rulerDim);
        p.drawText(QRectF(x + 3, 0, 40, TOP_H), Qt::AlignVCenter | Qt::AlignLeft, QString::number(b + 1));
    }

    // What is heard, with what is being dragged
    std::vector<takes::Part> parts = m_passage.parts;
    if (m_drag == Drag::Joint) {
        auto &a = parts[size_t(m_joint)], &b = parts[size_t(m_joint) + 1];
        a.to = b.from = m_now;
    }
    const auto [from, to] = painted();

    for (int take = 0; take < m_passage.count; ++take) {
        const QRectF r = row(take);
        bool heard = false;
        p.save();
        p.setClipRect(r);
        crisp::fill(p, r, take == m_hover && m_drag == Drag::None ? style.laneShade : style.lane);
        for (const double x : bars) crisp::vline(p, x, r.top(), r.bottom(), style.lineBar);
        Clip c = m_shown;
        takes::choose(c, take);
        const SamplePtr sound = SampleCache::instance().shown(c.audioPath);
        const double length = sound ? sampling::sourceTicks(c, sound->seconds(), tempo) : 0;
        c.points.clear();
        c.offset += m_passage.from - c.start;
        c.start = m_passage.from;
        c.length = m_passage.to - m_passage.from;
        const auto stretch = [&](int a, int b, const QColor& body, const QColor& ink) {
            const QRectF box(QPointF(xOf(a), r.top()), QPointF(xOf(b), r.bottom()));
            if (body.isValid()) crisp::fill(p, box, body);
            if (!sound || length <= 0) return;
            ArrangementStyle::ClipColors colors = lit;
            colors.content = ink;
            ClipPainter(p, style, px, [this](double tick) { return xOf(tick); })
                .audio(box.adjusted(0, -ClipPainter::BAND_H, 0, 0), colors, c, sound->peaks, length, r);
        };
        QColor quiet = t.textDim;
        quiet.setAlpha(110);
        stretch(m_passage.from, m_passage.to, {}, quiet);
        for (const takes::Part& part : parts) if (part.take == take) { heard = true; stretch(part.from, part.to, lit.body, lit.content); }
        if (m_drag == Drag::Paint && m_moved) {
            if (take == m_take) stretch(from, to, lit.body, lit.content);
            else for (const takes::Part& part : parts) {
                // What it takes the place of
                const int a = std::max(from, part.from), b = std::min(to, part.to);
                if (part.take == take && b > a) stretch(a, b, style.lane, quiet);
            }
        }
        for (const takes::Part& part : parts) if (part.take == take) {
            if (part.from > m_passage.from) crisp::vline(p, xOf(part.from), r.top(), r.bottom(), t.text);
            if (part.to < m_passage.to) crisp::vline(p, xOf(part.to), r.top(), r.bottom(), t.text);
        }
        p.restore();
        p.setFont(Theme::uiFont(8.5, heard ? QFont::DemiBold : QFont::Normal));
        p.setPen(heard ? t.text : t.textDim);
        p.drawText(QRectF(14, r.top(), LEFT_W - 16, r.height()), Qt::AlignVCenter | Qt::AlignLeft, QStringLiteral("Take %1").arg(take + 1));
    }
    if (m_head >= all.left() && m_head <= all.right()) crisp::vline(p, m_head, TOP_H - 4, height(), t.text);
}

// ---------------------------------------------------------------------------
// Edits
// ---------------------------------------------------------------------------
void TakesItem::use(int take, int from, int to) {
    if (!m_clip) return;
    if (to <= from) { from = m_passage.from; to = m_passage.to; }
    auto& a = App::get();
    std::map<QString, double> seconds;      // read before the project is held
    seconds[m_shown.audioPath] = 0;
    for (const SungTake& t : m_shown.sung) seconds[t.path] = 0;
    for (auto& [path, length] : seconds) if (const SamplePtr sound = SampleCache::instance().get(path)) length = sound->seconds();
    int played;
    {
        auto g = a.project().lock();
        const double tempo = a.project().tempoAt(m_shown.start);
        played = takes::use(a.project(), m_clip, from, to, take, [&](const Clip& c) { return sampling::sourceTicks(c, seconds[c.audioPath], tempo); });
    }
    if (!played) return;
    a.selectClip(played);
    a.notifyChanged(true);
    a.commit(QStringLiteral("Take %1").arg(take + 1));
}

void TakesItem::takeApart(int take) {
    auto& a = App::get();
    int made;
    { auto g = a.project().lock(); made = takes::apart(a.project(), m_clip, take); }
    if (!made) return;
    a.notifyChanged(true);
    a.commit(QStringLiteral("Take %1 on its own track").arg(take + 1));
    emit a.statusMessage(QStringLiteral("Take %1 is on a track of its own, under this one.").arg(take + 1));
}

void TakesItem::menu(int take) {
    auto* m = new QMenu;
    m->setAttribute(Qt::WA_DeleteOnClose);
    m->addAction(QStringLiteral("Use take %1 all along").arg(take + 1), this, [this, take] { use(take); });
    m->addAction(QStringLiteral("Put take %1 on a new track too").arg(take + 1), this, [this, take] { takeApart(take); });
    m->popup(QCursor::pos());
}

// ---------------------------------------------------------------------------
// Mouse and keyboard
// ---------------------------------------------------------------------------
void TakesItem::mousePressEvent(QMouseEvent* e) {
    e->accept();
    forceActiveFocus(Qt::MouseFocusReason);
    const int take = takeAt(e->position().y());
    if (take < 0 || !m_clip) return;
    if (e->button() == Qt::RightButton) { menu(take); return; }
    setKeepMouseGrab(true);     // the list behind does not scroll
    m_take = take;
    m_moved = false;
    m_pressX = e->position().x();
    m_joint = jointAt(e->position());
    m_drag = m_joint >= 0 ? Drag::Joint : Drag::Paint;
    m_anchor = m_now = m_joint >= 0 ? m_passage.parts[size_t(m_joint)].to : magnet(tickAt(m_pressX));
}

void TakesItem::mouseMoveEvent(QMouseEvent* e) {
    if (m_drag == Drag::None) return;
    const double x = e->position().x();
    if (!m_moved && std::abs(x - m_pressX) < 4) return;
    m_moved = true;
    if (m_drag == Drag::Joint) {
        const takes::Part &a = m_passage.parts[size_t(m_joint)], &b = m_passage.parts[size_t(m_joint) + 1];
        m_now = std::clamp(magnet(tickAt(x), m_joint), a.from, b.to);
    } else {
        m_now = magnet(tickAt(x));
    }
    update();
}

void TakesItem::mouseReleaseEvent(QMouseEvent* e) {
    const Drag was = std::exchange(m_drag, Drag::None);
    setKeepMouseGrab(false);
    update();
    if (was == Drag::None || e->button() != Qt::LeftButton) return;
    if (was == Drag::Joint) {
        if (!m_moved || m_now == m_anchor) return;
        // The part that grows takes the place of the other
        const auto &a = m_passage.parts[size_t(m_joint)], &b = m_passage.parts[size_t(m_joint) + 1];
        const auto [from, to] = painted();
        use(m_now > m_anchor ? a.take : b.take, from, to);
        return;
    }
    if (m_moved) {
        if (const auto [from, to] = painted(); to > from) use(m_take, from, to);
        return;
    }
    // A click: the whole part that is there
    const auto* part = m_passage.at(int(tickAt(m_pressX)));
    if (part && part->take != m_take) use(m_take, part->from, part->to);
    else if (part) App::get().selectClip(part->clip);
}

void TakesItem::mouseDoubleClickEvent(QMouseEvent* e) {
    e->accept();
    if (const int take = takeAt(e->position().y()); take >= 0 && e->button() == Qt::LeftButton) use(take);
}

void TakesItem::hoverMoveEvent(QHoverEvent* e) {
    const QPointF at = e->position();
    const int take = m_clip ? takeAt(at.y()) : -1, joint = jointAt(at);
    if (take != m_hover) { m_hover = take; update(); }
    setCursor(cursors::of(joint >= 0 ? cursors::Kind::SizeH : take >= 0 ? cursors::Kind::Band : cursors::Kind::Arrow));
    if (joint >= 0) Hints::instance()->hover(this, QStringLiteral("Joint\nDrag it to where one take leaves room for the other"), QRectF(xOf(m_passage.parts[size_t(joint)].to) - 2, row(take).top(), 4, ROW_H));
    else if (take >= 0) Hints::instance()->hover(this, QStringLiteral("Take %1\nDrag across what is good in it: that is what you hear. Click: this part. Double-click: all along. Ctrl+wheel: zoom").arg(take + 1), QRectF(0, row(take).top(), LEFT_W, ROW_H));
    else Hints::instance()->leave(this);
}
void TakesItem::hoverLeaveEvent(QHoverEvent*) { m_hover = -1; Hints::instance()->leave(this); update(); }

void TakesItem::wheelEvent(QWheelEvent* e) {
    const QPoint d = e->angleDelta();
    const bool along = (e->modifiers() & Qt::ShiftModifier) || std::abs(d.x()) > std::abs(d.y());
    if (!(e->modifiers() & Qt::ControlModifier) && !(along && zoomed())) { e->ignore(); return; }     // the list scrolls
    e->accept();
    double from = m_from, size = m_to - m_from;
    if (along) from -= double(d.x() ? d.x() : d.y()) / 1200 * size;
    else {
        const double where = std::clamp((e->position().x() - LEFT_W) / row(0).width(), 0.0, 1.0), fixed = m_from + where * size;
        size = std::clamp(size / std::pow(1.25, d.y() / 120.0), 0.01, 1.0);
        from = fixed - where * size;
    }
    m_from = std::clamp(from, 0.0, 1.0 - size);
    m_to = m_from + size;
    m_head = -1;
    emit viewChanged();
    update();
}

// Left, right: from part to part. Up, down: the take that is heard there
void TakesItem::keyPressEvent(QKeyEvent* e) {
    const auto& parts = m_passage.parts;
    const auto it = std::find_if(parts.begin(), parts.end(), [this](const takes::Part& x) { return x.clip == m_clip; });
    if (it == parts.end() || e->modifiers() != Qt::NoModifier) { e->ignore(); return; }
    if (e->key() == Qt::Key_Left && it != parts.begin()) App::get().selectClip((it - 1)->clip);
    else if (e->key() == Qt::Key_Right && it + 1 != parts.end()) App::get().selectClip((it + 1)->clip);
    else if (e->key() == Qt::Key_Up && it->take > 0) use(it->take - 1, it->from, it->to);
    else if (e->key() == Qt::Key_Down && it->take + 1 < m_passage.count) use(it->take + 1, it->from, it->to);
    else if (e->key() != Qt::Key_Left && e->key() != Qt::Key_Right && e->key() != Qt::Key_Up && e->key() != Qt::Key_Down) { e->ignore(); return; }
    describe();
}

void TakesItem::describe() {
    QString now;
    for (size_t i = 0; i < m_passage.parts.size(); ++i)
        if (m_passage.parts[i].clip == m_clip) now = QStringLiteral("Part %1 of %2: take %3 of %4").arg(i + 1).arg(m_passage.parts.size()).arg(m_passage.parts[i].take + 1).arg(m_passage.count);
    describe(int(QAccessible::Table), QStringLiteral("Takes"), now);
}

} // namespace halfstar
