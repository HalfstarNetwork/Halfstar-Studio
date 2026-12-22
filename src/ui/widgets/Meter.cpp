#include "Meter.h"
#include "ui/Theme.h"

#include <QPainter>
#include <QTimer>
#include <QWindow>
#include <QGuiApplication>
#include <cmath>

namespace halfstar {

UiClock& UiClock::instance() {
    static UiClock c;
    return c;
}

UiClock::UiClock() {
    auto* t = new QTimer(this);
    t->setTimerType(Qt::PreciseTimer);
    connect(t, &QTimer::timeout, this, [this, t] {
        // Every window reduced: nobody sees the meters, but a recording still ends where it must
        bool any = false, seen = false;
        for (const QWindow* w : QGuiApplication::topLevelWindows()) if (w->isVisible()) { any = true; seen |= !(w->windowStates() & Qt::WindowMinimized); }
        if (const int pace = any && !seen ? 100 : 16; pace != t->interval()) t->setInterval(pace);
        emit tick();
    });
    t->start(16);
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
    const QColor well = t.dark ? QColor(0x1b, 0x1c, 0x1f) : QColor(0xdc, 0xde, 0xe3);
    const bool v = m_orient == Qt::Vertical;
    const int len = v ? height() : width();
    const int thick = std::max(2, (v ? width() : height()) / 2);
    const float zeroDb = 60.f / 66.f, amber = 54.f / 66.f;
    for (int c = 0; c < 2; ++c) {
        auto seg = [&](float a, float b) {   // part of the bar between two normalized levels
            int s0 = int(a * len), s1 = int(b * len);
            return v ? QRect(c * thick, height() - s1, thick - 1, s1 - s0) : QRect(s0, c * thick, s1 - s0, thick - 1);
        };
        p.fillRect(seg(0.f, 1.f), well);
        const float lv = m_level[c];
        if (lv > 0.f) {
            p.fillRect(seg(0.f, std::min(lv, amber)), t.meterLow);
            if (lv > amber) p.fillRect(seg(amber, std::min(lv, zeroDb)), t.meterMid);
            if (lv > zeroDb) p.fillRect(seg(zeroDb, lv), t.meterHigh);
        }
        if (m_hold[c] > 0.01f) {
            int h = int(m_hold[c] * len);
            p.fillRect(v ? QRect(c * thick, height() - h, thick - 1, 1) : QRect(h, c * thick, 1, thick - 1),
                       m_hold[c] >= zeroDb ? t.meterHigh : t.textDim);
        }
    }
}

} // namespace halfstar
