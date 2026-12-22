#include "WaveMeter.h"
#include "MeterFeed.h"
#include "core/App.h"
#include "ui/Theme.h"

#include <QPainterPath>
#include <algorithm>
#include <cmath>

namespace halfstar {

WaveMeter::WaveMeter(QQuickItem* parent) : CrispItem(parent) {
    setAntialiasing(true);
    connect(&MeterFeed::instance(), &MeterFeed::fed, this, &WaveMeter::feed);
    connect(&MeterFeed::instance(), &MeterFeed::restarted, this, &WaveMeter::clear);
    connect(&Theme::instance(), &Theme::changed, this, [this] { update(); });
}

void WaveMeter::setSpan(int span) {
    if (span == m_span || span < 0 || span >= spans().size()) return;
    m_span = span;
    clear();
    emit spanChanged();
}

int WaveMeter::spanTicks() const {
    auto g = App::get().project().lock();
    const TimeSignature& meter = App::get().project().meter;
    switch (m_span) {
    case 0: return TICKS_PER_STEP;
    case 1: return meter.beatTicks();
    case 2: return std::max(TICKS_PER_STEP, meter.barTicks() / 2);
    case 3: return meter.barTicks();
    default: return 2 * meter.barTicks();
    }
}

void WaveMeter::clear() {
    for (Wave& w : m_waves) w.fill({});
    m_last[0] = m_last[1] = -1;
    update();
}

void WaveMeter::feed() {
    if (!isVisible()) return;
    auto& feed = MeterFeed::instance();
    const int ticks = spanTicks();
    for (int i = 0; i < 2; ++i) add(m_waves[i], m_last[i], m_free[i], feed.fresh(i), ticks, feed.ticksPerSample());
    float peak = 0.01f;
    for (const Wave& w : m_waves) for (const Column& c : w) peak = std::max({ peak, c.high, -c.low });
    m_peak = std::max(peak, m_peak * 0.985f);
    update();
}

void WaveMeter::paint(QPainter* p) {
    const auto& t = Theme::c();
    auto& feed = MeterFeed::instance();
    const double w = width(), h = height(), mid = h / 2;
    crisp::fill(*p, QRectF(0, 0, w, h), t.field);
    const int ticks = spanTicks();
    const int line = ticks <= TICKS_PER_STEP ? TICKS_PER_STEP / 4 : ticks <= 2 * PPQ ? TICKS_PER_STEP : PPQ;
    for (int at = line; at < ticks; at += line) crisp::vline(*p, at * w / ticks, 0, h, at % PPQ ? t.gridMinor : t.gridMajor);
    crisp::hline(*p, mid, 0, w, t.gridMajor);

    p->setRenderHint(QPainter::Antialiasing);
    const double scale = (mid - 6) / m_peak;
    for (int i = feed.compares() ? 1 : 0; i >= 0; --i) {
        QPainterPath path;
        const auto x = [&](int c) { return (c + 0.5) * w / COLUMNS; };
        path.moveTo(0, mid - m_waves[i][0].high * scale);
        for (int c = 0; c < COLUMNS; ++c) path.lineTo(x(c), mid - m_waves[i][size_t(c)].high * scale);
        for (int c = COLUMNS - 1; c >= 0; --c) path.lineTo(x(c), mid - m_waves[i][size_t(c)].low * scale);
        path.closeSubpath();
        QColor color = feed.color(i), fill = color;
        if (i) { color = fill = t.text; color.setAlpha(110); }
        fill.setAlpha(i ? 40 : 120);
        p->setPen(QPen(color, 1));
        p->setBrush(fill);
        p->drawPath(path);
    }
    if (m_last[0] >= 0) crisp::vline(*p, (m_last[0] + 1) * w / COLUMNS, 0, h, t.accent);
}

} // namespace halfstar
