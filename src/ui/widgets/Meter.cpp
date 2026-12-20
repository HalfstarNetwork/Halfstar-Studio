#include "Meter.h"
#include "ui/Theme.h"

#include <QPainter>
#include <QTimer>
#include <cmath>

namespace halfstar {

UiClock& UiClock::instance() {
    static UiClock c;
    return c;
}

UiClock::UiClock() {
    auto* t = new QTimer(this);
    t->setTimerType(Qt::PreciseTimer);
    connect(t, &QTimer::timeout, this, &UiClock::tick);
    t->start(33);
}

Meter::Meter(QWidget* parent, Qt::Orientation o) : QWidget(parent), m_orient(o) {
    connect(&UiClock::instance(), &UiClock::tick, this, [this] {
        if (!m_src || !isVisible()) return;
        bool changed = false;
        for (int c = 0; c < 2; ++c) {
            float pk = m_src(c);
            float db = pk > 1e-5f ? 20.f * std::log10(pk) : -90.f;
            float norm = std::clamp((db + 60.f) / 66.f, 0.f, 1.f); // -60 dB .. +6 dB
            if (std::abs(norm - m_level[c]) > 0.002f) changed = true;
            m_level[c] = norm;
            if (norm >= m_hold[c]) { m_hold[c] = norm; m_holdAge[c] = 0; }
            else if (++m_holdAge[c] > 30) m_hold[c] = std::max(0.f, m_hold[c] - 0.02f), changed = true;
        }
        if (changed) update();
    });
}

QSize Meter::sizeHint() const { return m_orient == Qt::Vertical ? QSize(14, 120) : QSize(120, 10); }

void Meter::paintEvent(QPaintEvent*) {
    const auto& t = Theme::c();
    QPainter p(this);
    p.fillRect(rect(), t.window);
    const bool v = m_orient == Qt::Vertical;
    const int len = v ? height() : width();
    const int thick = (v ? width() : height()) / 2;
    const float zeroDb = 60.f / 66.f;
    for (int c = 0; c < 2; ++c) {
        int fill = int(m_level[c] * len);
        QRect bar = v ? QRect(c * thick, height() - fill, thick - 1, fill) : QRect(0, c * thick, fill, thick - 1);
        QLinearGradient g = v ? QLinearGradient(0, height(), 0, 0) : QLinearGradient(0, 0, width(), 0);
        g.setColorAt(0, t.meterLow);
        g.setColorAt(0.75, t.meterLow);
        g.setColorAt(0.86, t.meterMid);
        g.setColorAt(zeroDb, t.meterHigh);
        g.setColorAt(1, t.meterHigh);
        p.fillRect(bar, g);
        int h = int(m_hold[c] * len);
        p.fillRect(v ? QRect(c * thick, height() - h, thick - 1, 2) : QRect(h, c * thick, 2, thick - 1),
                   m_hold[c] >= zeroDb ? t.meterHigh : t.text);
    }
    // repère 0 dB
    int z = int(zeroDb * len);
    p.setPen(QColor(255, 255, 255, 60));
    if (v) p.drawLine(0, height() - z, width(), height() - z);
    else p.drawLine(z, 0, z, height());
}

} // namespace halfstar
