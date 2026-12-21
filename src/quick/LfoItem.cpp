#include "LfoItem.h"
#include "core/App.h"
#include "core/Modulation.h"
#include "ui/Theme.h"
#include "ui/widgets/Meter.h"

#include <QPainterPath>
#include <algorithm>
#include <cmath>

namespace halfstar {

LfoItem::LfoItem(QQuickItem* parent) : CrispItem(parent) {
    setImplicitSize(150, 54);
    connect(&Theme::instance(), &Theme::changed, this, [this] { update(); });
    connect(&UiClock::instance(), &UiClock::tick, this, &LfoItem::tick);
}

void LfoItem::setLfo(int id) {
    if (id == m_lfo) return;
    m_lfo = id;
    m_shown.clear();
    emit lfoChanged();
    tick();
}

void LfoItem::tick() {
    if (!isVisible()) return;
    auto& a = App::get();
    std::vector<float> values;
    bool on = false;
    {
        auto g = a.project().lock();
        for (const Lfo& l : a.project().lfos) if (l.id == m_lfo) { values = l.values; on = l.on; }
    }
    double at = -1;
    if (on && values.size() >= modulation::LfoP::Count && a.engine().isPlaying()) {
        const double turns = a.engine().positionTicks() / (2 * modulation::cycleTicks(int(values[modulation::LfoP::Rate])));
        at = turns - std::floor(turns);
    }
    // Random shapes are other ones at each cycle: they are drawn again as the song goes
    if (values == m_shown && at == m_at) return;
    m_shown = values;
    m_at = at;
    update();
}

void LfoItem::paint(QPainter* p) {
    using namespace modulation;
    const auto& t = Theme::c();
    p->setRenderHint(QPainter::Antialiasing);
    const QRectF r = QRectF(0, 0, width(), height()).adjusted(0.5, 0.5, -0.5, -0.5);
    p->setPen(QPen(t.border, 1));
    p->setBrush(t.field);
    p->drawRoundedRect(r, 5, 5);
    if (m_shown.size() < LfoP::Count) return;
    const QRectF in = r.adjusted(6, 7, -6, -7);
    crisp::hline(*p, in.center().y(), in.left(), in.right(), t.border);

    Lfo lfo;
    lfo.id = m_lfo;
    lfo.values = m_shown;
    const double span = 2 * cycleTicks(int(m_shown[LfoP::Rate]));
    const double first = m_at < 0 ? 0 : std::floor(App::get().engine().positionTicks() / span) * span;
    const float depth = m_shown[LfoP::Depth];
    const auto y = [&](double at) { return in.center().y() - lfoValue(lfo, first + at * span) * depth * in.height() / 2; };
    QPainterPath path;
    const int steps = std::max(2, int(in.width()) * 2);
    for (int i = 0; i <= steps; ++i) {
        const double at = std::min(double(i) / steps, 0.99999);
        const QPointF pt(in.left() + in.width() * i / steps, y(at));
        if (i) path.lineTo(pt); else path.moveTo(pt);
    }
    p->setBrush(Qt::NoBrush);
    p->setPen(QPen(t.accent, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p->drawPath(path);
    if (m_at < 0) return;
    p->setPen(Qt::NoPen);
    p->setBrush(t.text);
    p->drawEllipse(QPointF(in.left() + in.width() * m_at, y(m_at)), 3, 3);
}

} // namespace halfstar
