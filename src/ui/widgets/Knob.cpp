#include "Knob.h"
#include "core/App.h"
#include "ui/Theme.h"

#include <QContextMenuEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QToolTip>
#include <cmath>

namespace halfstar {

Knob::Knob(QWidget* parent) : QWidget(parent) {
    setCursor(Qt::SizeVerCursor);
    setFocusPolicy(Qt::NoFocus);
    connect(&Theme::instance(), &Theme::changed, this, qOverload<>(&QWidget::update));
}

QSize Knob::sizeHint() const { return m_compact ? QSize(26, 26) : QSize(64, 66); }

void Knob::bind(const QString& paramId, const QString& label) {
    m_paramId = paramId;
    auto& p = App::get().project();
    auto g = p.lock();
    ParamRef r = resolveParam(p, paramId);
    if (r.valid()) {
        m_info = r.info;
        m_value = *r.value;
        m_label = label.isEmpty() ? r.info.name : label;
    }
    setToolTip(m_label + QStringLiteral("\nDouble-clic : valeur par défaut · Clic droit : automation"));
    update();
}

void Knob::setInfo(const ParamInfo& info, const QString& label) {
    m_info = info;
    m_label = label;
    m_value = info.def;
    setToolTip(label);
    update();
}

void Knob::setValue(float v, bool emitSignal) {
    m_value = v;
    update();
    if (emitSignal) emit valueChanged(v);
}

void Knob::refresh() {
    if (m_paramId.isEmpty() || m_dragging) return;
    auto& p = App::get().project();
    auto g = p.lock();
    ParamRef r = resolveParam(p, m_paramId);
    if (r.valid() && *r.value != m_value) { m_value = *r.value; update(); }
}

void Knob::writeToProject() {
    if (m_paramId.isEmpty()) return;
    auto& p = App::get().project();
    auto g = p.lock();
    ParamRef r = resolveParam(p, m_paramId);
    if (r.valid()) *r.value = m_value;
}

void Knob::setNorm(float n) {
    float v = m_info.toValue(std::clamp(n, 0.f, 1.f));
    if (v == m_value) return;
    m_value = v;
    writeToProject();
    update();
    emit valueChanged(v);
}

void Knob::paintEvent(QPaintEvent*) {
    const auto& t = Theme::c();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QColor col = m_color.isValid() ? m_color : t.accent;
    const int d = m_compact ? std::min(width(), height()) - 2 : std::min(width() - 22, 36);
    QRectF r((width() - d) / 2.0, m_compact ? (height() - d) / 2.0 : 4.0, d, d);

    const float startA = 225.f, span = -270.f;
    const bool bipolar = m_info.min < 0 && m_info.max > 0;
    const float n = norm();
    QPen track(t.dark ? t.border.lighter(115) : t.border, m_compact ? 2.5 : 3, Qt::SolidLine, Qt::RoundCap);
    p.setPen(track);
    p.drawArc(r.adjusted(3, 3, -3, -3), int(startA * 16), int(span * 16));

    QPen val(col, m_compact ? 2.5 : 3, Qt::SolidLine, Qt::RoundCap);
    p.setPen(val);
    float from = bipolar ? 0.5f : 0.f;
    p.drawArc(r.adjusted(3, 3, -3, -3), int((startA + span * from) * 16), int(span * (n - from) * 16));

    // corps
    QRectF body = r.adjusted(d * 0.2, d * 0.2, -d * 0.2, -d * 0.2);
    p.setPen(QPen(t.border, 1));
    p.setBrush(t.dark ? t.raised.lighter(108) : t.raised);
    p.drawEllipse(body);
    float a = (startA + span * n) * float(M_PI) / 180.f;
    QPointF c = body.center();
    float rr = float(body.width()) * 0.42f;
    p.setPen(QPen(t.text, 1.6, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(c + QPointF(std::cos(a) * rr * 0.35, -std::sin(a) * rr * 0.35), c + QPointF(std::cos(a) * rr, -std::sin(a) * rr));

    if (!m_compact) {
        p.setPen(m_dragging ? t.text : t.textDim);
        QFont f = font(); f.setPointSizeF(7.5); p.setFont(f);
        QString txt = m_dragging ? m_info.format(m_value) : m_label;
        p.drawText(QRect(0, int(r.bottom()) + 2, width(), 28), Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap,
                   fontMetrics().elidedText(txt, Qt::ElideRight, width() * 2));
    }
}

void Knob::mousePressEvent(QMouseEvent* e) {
    if (e->button() != Qt::LeftButton) return;
    m_dragging = true;
    m_lastPos = e->globalPosition().toPoint();
    m_dragNorm = norm();
    update();
}

void Knob::mouseMoveEvent(QMouseEvent* e) {
    if (!m_dragging) return;
    QPoint gp = e->globalPosition().toPoint();
    int dy = m_lastPos.y() - gp.y();
    m_lastPos = gp;
    float speed = (e->modifiers() & Qt::ShiftModifier) ? 0.0015f : 0.006f;
    m_dragNorm = std::clamp(m_dragNorm + dy * speed, 0.f, 1.f);
    setNorm(m_dragNorm);
    QToolTip::showText(e->globalPosition().toPoint() + QPoint(12, 0), m_label + " : " + m_info.format(m_value), this);
}

void Knob::mouseReleaseEvent(QMouseEvent*) {
    if (!m_dragging) return;
    m_dragging = false;
    update();
    emit editingFinished();
    if (!m_paramId.isEmpty()) App::get().commit(QStringLiteral("Réglage : %1").arg(m_label));
}

void Knob::mouseDoubleClickEvent(QMouseEvent*) {
    m_value = m_info.def;
    writeToProject();
    update();
    emit valueChanged(m_value);
    emit editingFinished();
    if (!m_paramId.isEmpty()) App::get().commit(QStringLiteral("Réinitialiser %1").arg(m_label));
}

void Knob::wheelEvent(QWheelEvent* e) {
    float step = (e->angleDelta().y() > 0 ? 1.f : -1.f) * ((m_info.kind == ParamKind::Int) ? 1.f / std::max(1.f, m_info.max - m_info.min) : 0.02f);
    setNorm(norm() + step);
    emit editingFinished();
    if (!m_paramId.isEmpty()) App::get().commit(QStringLiteral("Réglage : %1").arg(m_label));
    e->accept();
}

void Knob::contextMenuEvent(QContextMenuEvent* e) {
    QMenu m(this);
    m.addAction(QStringLiteral("Valeur par défaut"), this, [this] { mouseDoubleClickEvent(nullptr); });
    if (!m_paramId.isEmpty()) {
        m.addSeparator();
        m.addAction(QStringLiteral("Créer une automation"), this, [this] {
            App::get().createAutomation(m_paramId);
        });
    }
    m.exec(e->globalPos());
}

} // namespace halfstar
