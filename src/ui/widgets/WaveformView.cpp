#include "WaveformView.h"
#include "ui/Theme.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>

namespace halfstar {

WaveformView::WaveformView(QWidget* parent) : QWidget(parent) {
    setMinimumHeight(70);
    connect(&Theme::instance(), &Theme::changed, this, qOverload<>(&QWidget::update));
}

void WaveformView::paintEvent(QPaintEvent*) {
    const auto& t = Theme::c();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QRectF r = rect().adjusted(1, 1, -1, -1);
    p.setPen(t.border);
    p.setBrush(t.window);
    p.drawRoundedRect(r, 6, 6);
    if (!m_sample || m_sample->peaks.empty()) {
        p.setPen(t.textDim);
        p.drawText(rect(), Qt::AlignCenter, QStringLiteral("Glisse un sample ici, ou clique sur « Charger »"));
        return;
    }
    const QColor col = m_color.isValid() ? m_color : t.accent;
    const auto& pk = m_sample->peaks;
    const float mid = float(r.center().y());
    const float h = float(r.height()) * 0.45f;
    QPainterPath path;
    const int w = int(r.width());
    for (int x = 0; x < w; ++x) {
        float v = pk[size_t(x * int(pk.size()) / std::max(1, w))];
        float y = v * h;
        path.moveTo(r.left() + x, mid - y);
        path.lineTo(r.left() + x, mid + y);
    }
    p.setPen(QPen(col, 1));
    p.drawPath(path);

    if (m_start > 0) {
        float x = float(r.left() + m_start * r.width());
        p.fillRect(QRectF(r.left(), r.top(), x - r.left(), r.height()), QColor(0, 0, 0, 110));
    }
    if (m_slices.size() > 1) {
        QFont f = font(); f.setPointSizeF(7.5); p.setFont(f);
        for (size_t i = 0; i < m_slices.size(); ++i) {
            float x = float(r.left() + m_slices[i] * r.width());
            p.setPen(QPen(t.accent2, 1));
            p.drawLine(QPointF(x, r.top()), QPointF(x, r.bottom()));
            p.setPen(t.text);
            p.drawText(QPointF(x + 3, r.top() + 11), QString::number(i + 1));
        }
    }
}

void WaveformView::mousePressEvent(QMouseEvent* e) {
    if (m_slices.size() < 2) return;
    float f = float(e->position().x() / width());
    int idx = 0;
    for (size_t i = 0; i < m_slices.size(); ++i) if (f >= m_slices[i]) idx = int(i);
    emit sliceClicked(idx);
}

} // namespace halfstar
