#include "SpectrogramMeter.h"
#include "MeterFeed.h"
#include "core/App.h"
#include "quick/SpectrumAnalyser.h"
#include "ui/Theme.h"

#include <QHoverEvent>
#include <algorithm>
#include <cmath>

namespace halfstar {

static constexpr int BANDS = SpectrumAnalyser::BANDS;

SpectrogramMeter::SpectrogramMeter(QQuickItem* parent) : CrispItem(parent), m_image(COLUMNS, BANDS, QImage::Format_RGB32) {
    setAcceptHoverEvents(true);
    connect(&MeterFeed::instance(), &MeterFeed::fed, this, &SpectrogramMeter::feed);
    connect(&MeterFeed::instance(), &MeterFeed::restarted, this, &SpectrogramMeter::clear);
    connect(&Theme::instance(), &Theme::changed, this, &SpectrogramMeter::clear);
    clear();
}

void SpectrogramMeter::clear() {
    m_image.fill(Theme::c().field);
    m_recent.assign(size_t(SpectrumAnalyser::SIZE), 0.f);
    m_at = 0;
    m_due = 0;
    update();
}

// From nothing to very loud: the background, the colour of the track, then towards the ink of the text
static QRgb shade(float level, const QColor& quiet, const QColor& middle, const QColor& loud) {
    const auto mix = [](const QColor& a, const QColor& b, float k) { return qRgb(int(a.red() + (b.red() - a.red()) * k), int(a.green() + (b.green() - a.green()) * k), int(a.blue() + (b.blue() - a.blue()) * k)); };
    const float v = std::clamp((level - 0.25f) / 0.7f, 0.f, 1.f);
    return v < 0.65f ? mix(quiet, middle, v / 0.65f) : mix(middle, loud, (v - 0.65f) / 0.35f);
}

void SpectrogramMeter::feed() {
    if (!isVisible()) return;
    const auto& fresh = MeterFeed::instance().fresh(0);
    const double rate = App::get().engine().sampleRate(), hop = SECONDS * rate / COLUMNS;
    const QColor middle = MeterFeed::instance().color(0);
    bool drawn = false;
    size_t from = 0;
    const auto take = [&](size_t to) {
        const size_t count = std::min(to - from, m_recent.size());
        std::move(m_recent.begin() + std::ptrdiff_t(count), m_recent.end(), m_recent.begin());
        for (size_t i = 0; i < count; ++i) { const auto& s = fresh[to - count + i]; m_recent[m_recent.size() - count + i] = (s.left + s.right) * 0.5f; }
        from = to;
    };
    for (; m_due < double(fresh.size()); m_due += hop) {
        take(std::max(from, size_t(std::max(0.0, m_due))));
        const auto db = SpectrumAnalyser::decibels(m_recent, rate);
        for (int b = 0; b < BANDS; ++b) m_image.setPixel(m_at, BANDS - 1 - b, shade(SpectrumAnalyser::height(db[size_t(b)]), Theme::c().field, middle, Theme::c().text));
        m_at = (m_at + 1) % COLUMNS;
        drawn = true;
    }
    take(fresh.size());
    m_due -= double(fresh.size());
    if (drawn) update();
}

void SpectrogramMeter::paint(QPainter* p) {
    const auto& t = Theme::c();
    const double w = width(), h = height();
    p->setRenderHint(QPainter::SmoothPixmapTransform);
    const double split = w * (COLUMNS - m_at) / COLUMNS;
    p->drawImage(QRectF(0, 0, split, h), m_image, QRectF(m_at, 0, COLUMNS - m_at, BANDS));
    if (m_at) p->drawImage(QRectF(split, 0, w - split, h), m_image, QRectF(0, 0, m_at, BANDS));
    p->setFont(Theme::uiFont(7));
    for (const auto& [f, label] : { std::pair(50.0, "50"), std::pair(100.0, "100"), std::pair(200.0, "200"), std::pair(500.0, "500"), std::pair(1000.0, "1k"), std::pair(2000.0, "2k"), std::pair(5000.0, "5k"), std::pair(10000.0, "10k") }) {
        const double y = h - std::log(f / SpectrumAnalyser::LOW) / std::log(SpectrumAnalyser::HIGH / SpectrumAnalyser::LOW) * h;
        QColor line = t.text;
        line.setAlpha(28);
        crisp::hline(*p, y, 0, w, line);
        p->setPen(t.textDim);
        p->drawText(QRectF(4, y - 12, 32, 11), Qt::AlignLeft | Qt::AlignVCenter, QString::fromLatin1(label));
    }
}

void SpectrogramMeter::hoverMoveEvent(QHoverEvent* e) {
    const double f = SpectrumAnalyser::frequency((1 - e->position().y() / std::max(1.0, height())) * BANDS);
    const int key = int(std::lround(69 + 12 * std::log2(f / 440)));
    m_under = QStringLiteral("%1 · %2").arg(f >= 1000 ? QStringLiteral("%1 kHz").arg(f / 1000, 0, 'f', 1) : QStringLiteral("%1 Hz").arg(std::lround(f)), noteName(key));
    emit underChanged();
}
void SpectrogramMeter::hoverLeaveEvent(QHoverEvent*) { m_under.clear(); emit underChanged(); }

} // namespace halfstar
