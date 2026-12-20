#include "Fader.h"
#include "Meter.h"
#include "ui/Theme.h"

#include <QMouseEvent>
#include <QPainter>
#include <QToolTip>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

namespace halfstar {

// Fader law: position (0..1) ↔ dB, piecewise linear like a console fader
// (top of the travel is +3 dB, like the engine's fader gain)
static const float kPos[] = { 0.f, 0.07f, 0.22f, 0.40f, 0.58f, 0.74f, 0.89f, 1.f };
static const float kDb[] = { -90.f, -60.f, -36.f, -24.f, -12.f, -6.f, 0.f, 3.f };
static constexpr int kPoints = 8;

static float posToDb(float p) {
    p = std::clamp(p, 0.f, 1.f);
    for (int i = 1; i < kPoints; ++i)
        if (p <= kPos[i]) {
            float t = (p - kPos[i - 1]) / (kPos[i] - kPos[i - 1]);
            return kDb[i - 1] + t * (kDb[i] - kDb[i - 1]);
        }
    return 3.f;
}
static float dbToPos(float db) {
    db = std::clamp(db, -90.f, 3.f);
    for (int i = 1; i < kPoints; ++i)
        if (db <= kDb[i]) {
            float t = (db - kDb[i - 1]) / (kDb[i] - kDb[i - 1]);
            return kPos[i - 1] + t * (kPos[i] - kPos[i - 1]);
        }
    return 1.f;
}

float Fader::gainToPos(float g) { return g <= 1e-5f ? 0.f : dbToPos(20.f * std::log10(g)); }
float Fader::posToGain(float p) { return p <= 0.001f ? 0.f : std::pow(10.f, posToDb(p) / 20.f); }
QString Fader::gainText(float g) {
    if (g <= 1e-5f) return QStringLiteral("-inf");
    float db = 20.f * std::log10(g);
    return QString::number(db, 'f', 1);
}

Fader::Fader(QWidget* parent) : QWidget(parent) {
    setCursor(Qt::PointingHandCursor);
    setToolTip(QStringLiteral("Volume · double-click to reset · Ctrl+drag for fine control"));
    connect(&UiClock::instance(), &UiClock::tick, this, [this] {
        if (!m_src || !isVisible()) return;
        bool changed = false;
        for (int c = 0; c < 2; ++c) {
            float lv = meterPos(m_src(c));
            // fast attack, smooth release
            float nl = lv > m_level[c] ? lv : std::max(lv, m_level[c] - 0.025f);
            if (std::abs(nl - m_level[c]) > 0.001f) changed = true;
            m_level[c] = nl;
            if (nl >= m_hold[c]) { m_hold[c] = nl; m_holdAge[c] = 0; }
            else if (++m_holdAge[c] > 40) { m_hold[c] = std::max(0.f, m_hold[c] - 0.015f); changed = true; }
        }
        if (changed) update();
    });
}

void Fader::setGain(float g) {
    g = std::clamp(g, 0.f, 1.4125f);
    if (std::abs(g - m_gain) < 1e-6f) return;
    m_gain = g;
    update();
}

// Meters show up to +6 dB above the fader's 0 dB: reuse the fader law, scaled
float Fader::meterPos(float peak) const {
    if (peak <= 1e-5f) return 0.f;
    float db = 20.f * std::log10(peak);
    return dbToPos(std::min(db, 3.f));
}

QRect Fader::travel() const {
    // vertical range of the cap centre
    return QRect(0, 10, width(), height() - 20);
}
int Fader::yForPos(float p) const { QRect t = travel(); return t.bottom() - int(std::round(p * t.height())); }
float Fader::posForY(int y) const { QRect t = travel(); return std::clamp(float(t.bottom() - y) / float(t.height()), 0.f, 1.f); }

void Fader::paintEvent(QPaintEvent*) {
    const auto& t = Theme::c();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, false);
    const int w = width();
    const int slotX = int(w * 0.46);  // fader slot; scale on the left, meters on the right
    const int meterX = slotX + 15;
    const int meterW = 4;

    // Scale ticks and labels (left)
    QFont f = Theme::uiFont(7);
    p.setFont(f);
    const int marks[] = { 3, 0, -6, -12, -24, -36, -60 };
    for (int db : marks) {
        int y = yForPos(dbToPos(float(db)));
        p.setPen(t.textDim);
        p.drawText(QRect(0, y - 6, slotX - 15, 12), Qt::AlignRight | Qt::AlignVCenter, db > 0 ? QStringLiteral("+%1").arg(db) : QString::number(std::abs(db)));
        p.setPen(t.border);
        p.drawLine(slotX - 13, y, slotX - 11, y);
    }

    // Slot
    QRect tr = travel();
    p.fillRect(QRect(slotX - 1, tr.top(), 3, tr.height() + 1), t.dark ? QColor(0x1b, 0x1c, 0x1f) : QColor(0xc4, 0xc7, 0xce));

    // Meters
    for (int c = 0; c < 2; ++c) {
        QRect bar(meterX + c * (meterW + 1), tr.top(), meterW, tr.height() + 1);
        p.fillRect(bar, t.dark ? QColor(0x1b, 0x1c, 0x1f) : QColor(0xdc, 0xde, 0xe3));
        int top = yForPos(m_level[c]);
        if (m_level[c] > 0.f) {
            // flat colour zones: green below -6 dB, amber to 0 dB, red at clip
            int yAmber = yForPos(dbToPos(-6.f));
            QRect fill(bar.left(), top, meterW, bar.bottom() - top + 1);
            p.fillRect(fill.intersected(QRect(bar.left(), yAmber, meterW, bar.bottom() - yAmber + 1)), t.meterLow);
            p.fillRect(fill.intersected(QRect(bar.left(), bar.top() + 1, meterW, yAmber - bar.top() - 1)), t.meterMid);
            const float clip = dbToPos(0.f);
            if (m_level[c] >= clip) p.fillRect(QRect(bar.left(), top, meterW, yForPos(clip) - top + 1), t.meterHigh);
        }
        if (m_hold[c] > 0.f) p.fillRect(QRect(bar.left(), yForPos(m_hold[c]), meterW, 1), m_hold[c] >= dbToPos(0.f) ? t.meterHigh : t.textDim);
    }

    // Cap
    p.setRenderHint(QPainter::Antialiasing, true);
    int cy = yForPos(gainToPos(m_gain));
    QRectF cap(slotX - 10.5, cy - 9.5, 22, 19);
    p.setPen(QPen(t.dark ? QColor(0x15, 0x16, 0x18) : QColor(0x9a, 0x9e, 0xa8), 1));
    p.setBrush(t.dark ? QColor(0xc9, 0xcb, 0xd0) : QColor(0xfb, 0xfb, 0xfc));
    p.drawRoundedRect(cap, 2.5, 2.5);
    p.setRenderHint(QPainter::Antialiasing, false);
    p.setPen(QPen(t.dark ? QColor(0x2a, 0x2b, 0x2f) : QColor(0x55, 0x58, 0x60), 1));
    p.drawLine(int(cap.left()) + 3, cy, int(cap.right()) - 3, cy);
}

void Fader::mousePressEvent(QMouseEvent* e) {
    if (e->button() != Qt::LeftButton) return;
    int cy = yForPos(gainToPos(m_gain));
    int y = int(e->position().y());
    m_lastY = y;
    m_drag = true;
    if (std::abs(y - cy) <= 10) m_grabOffset = y - cy;   // grabbed the cap
    else {                                                // jump to the click
        m_grabOffset = 0;
        m_gain = posToGain(posForY(y));
        emit gainChanged(m_gain);
        update();
    }
}

void Fader::mouseMoveEvent(QMouseEvent* e) {
    if (!m_drag) return;
    const int y = int(e->position().y());
    float pos;
    if (e->modifiers() & Qt::ControlModifier)   // fine: a fifth of the mouse travel
        pos = gainToPos(m_gain) - float(y - m_lastY) * 0.2f / float(std::max(1, travel().height()));
    else pos = posForY(y - m_grabOffset);
    m_lastY = y;
    m_gain = posToGain(pos);
    emit gainChanged(m_gain);
    QToolTip::showText(e->globalPosition().toPoint(), gainText(m_gain) + QStringLiteral(" dB"), this);
    update();
}

void Fader::mouseReleaseEvent(QMouseEvent*) {
    if (!m_drag) return;
    m_drag = false;
    emit editingFinished();
}

void Fader::mouseDoubleClickEvent(QMouseEvent*) {
    m_gain = m_default;
    emit gainChanged(m_gain);
    emit editingFinished();
    update();
}

void Fader::wheelEvent(QWheelEvent* e) {
    float step = (e->modifiers() & Qt::ControlModifier) ? 0.005f : 0.02f;
    float pos = gainToPos(m_gain) + (e->angleDelta().y() > 0 ? step : -step);
    m_gain = posToGain(std::clamp(pos, 0.f, 1.f));
    emit gainChanged(m_gain);
    emit editingFinished();
    update();
}

} // namespace halfstar
