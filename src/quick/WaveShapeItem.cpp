#include "WaveShapeItem.h"
#include "ui/Cursors.h"
#include "Hints.h"
#include "core/App.h"
#include "core/NativePlugins.h"
#include "ui/Theme.h"
#include "ui/widgets/Meter.h"

#include <QMouseEvent>
#include <QPainterPath>
#include <cmath>

namespace halfstar {

static constexpr int kGhosts = 14, kPoints = 256;

WaveShapeItem::WaveShapeItem(QQuickItem* parent) : CrispItem(parent) {
    setAcceptedMouseButtons(Qt::LeftButton);
    setAcceptHoverEvents(true);
    setAntialiasing(true);
    connect(this, &WaveShapeItem::sourceChanged, this, [this] { setCursor(cursors::of(m_position < 0 ? cursors::Kind::Arrow : cursors::Kind::SizeV)); m_values.clear(); refresh(); });
    connect(&UiClock::instance(), &UiClock::tick, this, [this] { if (isVisible()) refresh(); });    // knobs, automation, undo
    connect(&Theme::instance(), &Theme::changed, this, [this] { update(); });
}

void WaveShapeItem::refresh() {
    std::vector<float> values;
    {
        auto& p = App::get().project();
        auto g = p.lock();
        const Track* t = p.track(m_prefix.section('/', 1, 1).toInt());
        if (!t || int(t->type) != m_type) return;
        values = t->params;
    }
    if (values == m_values || values.size() < instrumentParams(InstrumentType(m_type)).size()) return;
    m_values = std::move(values);
    update();
}

void WaveShapeItem::set(float value) {
    auto& p = App::get().project();
    {
        auto g = p.lock();
        ParamRef r = resolveParam(p, param());
        if (r.valid()) *r.value = std::clamp(value, r.info.min, r.info.max);
    }
    refresh();
}

void WaveShapeItem::mousePressEvent(QMouseEvent* e) {
    Hints::instance()->leave(this);
    m_drag = m_position >= 0 && !m_values.empty();
    m_moved = false;
    m_lastY = e->position().y();
}
void WaveShapeItem::mouseMoveEvent(QMouseEvent* e) {
    if (!m_drag) return;
    const double by = (m_lastY - e->position().y()) / std::max(40.0, height()) * (e->modifiers() & Qt::ShiftModifier ? 0.2 : 1.0);
    m_lastY = e->position().y();
    m_moved = true;
    set(m_values[size_t(m_position)] + float(by));
}
void WaveShapeItem::mouseReleaseEvent(QMouseEvent*) {
    if (m_drag && m_moved) App::get().commit(QStringLiteral("Adjust Position"));
    m_drag = false;
}
void WaveShapeItem::mouseDoubleClickEvent(QMouseEvent*) {
    if (m_position < 0 || m_values.empty()) return;
    set(instrumentParams(InstrumentType(m_type))[size_t(m_position)].def);
    App::get().commit(QStringLiteral("Reset Position"));
}
void WaveShapeItem::hoverEnterEvent(QHoverEvent*) {
    if (m_position < 0) { Hints::instance()->enter(this, QStringLiteral("%1\nWhat the instrument plays with these settings").arg(m_name)); return; }
    Hints::instance()->enter(this, QStringLiteral("Wave %1\nOne turn of the wave. It changes shape along its table: drag up or down to move in it, Shift for fine moves").arg(m_name));
}
void WaveShapeItem::hoverLeaveEvent(QHoverEvent*) { Hints::instance()->leave(this); }

void WaveShapeItem::paint(QPainter* pp) {
    QPainter& p = *pp;
    const auto& t = Theme::c();
    crisp::fill(p, QRectF(0, 0, width(), height()), t.field);
    if (m_values.empty()) return;
    const QString feature = nativeProvides(InstrumentType(m_type));
    // The table seen from the side: its first wave in front, the last one behind
    const bool deep = m_position >= 0;      // a wave that does not move has no depth
    const double depthX = deep ? width() * 0.16 : 0, depthY = deep ? height() * 0.34 : 0, w = width() - depthX - 24, h = height() - depthY - 20;
    std::vector<float> values = m_values, wave(kPoints);
    const auto path = [&](float position, QPainterPath& out) {
        if (m_position >= 0) values[size_t(m_position)] = position;
        if (!native::picture(feature, m_which, values, wave)) return false;
        const double x = 12 + position * depthX, y = height() - 10 - h / 2 - position * depthY;
        for (int i = 0; i <= kPoints; ++i) {
            const QPointF at(x + w * i / kPoints, y - std::clamp(double(wave[size_t(i % kPoints)]), -1.3, 1.3) / 1.3 * h / 2);
            if (i) out.lineTo(at); else out.moveTo(at);
        }
        return true;
    };
    p.setBrush(Qt::NoBrush);
    QColor ghost = t.textDim;
    if (m_position >= 0) for (int i = kGhosts - 1; i >= 0; --i) {
        QPainterPath shape;
        const float position = float(i) / (kGhosts - 1);
        if (!path(position, shape)) return;
        ghost.setAlpha(105 - int(70 * position));
        p.setPen(QPen(ghost, 1));
        p.drawPath(shape);
    }
    QPainterPath now;
    if (!path(m_position >= 0 ? m_values[size_t(m_position)] : 0.f, now)) return;
    p.setPen(QPen(t.accent, 2));
    p.drawPath(now);
    p.setFont(Theme::uiFont(8, QFont::DemiBold));
    p.setPen(t.textDim);
    p.drawText(QRectF(8, 5, 40, 14), Qt::AlignLeft | Qt::AlignVCenter, m_name);
}

} // namespace halfstar
