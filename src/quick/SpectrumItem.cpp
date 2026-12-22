#include "SpectrumItem.h"
#include "ReferenceController.h"
#include "core/App.h"
#include "ui/Theme.h"
#include "ui/widgets/Meter.h"

#include <QPainterPath>
#include <cmath>

namespace halfstar {

static constexpr int kBands = SpectrumAnalyser::BANDS;
static constexpr double kLow = SpectrumAnalyser::LOW, kHigh = SpectrumAnalyser::HIGH;

SpectrumItem::SpectrumItem(QQuickItem* parent) : CrispItem(parent) {
    setAntialiasing(true);
    connect(&UiClock::instance(), &UiClock::tick, this, &SpectrumItem::tick);
    connect(&Theme::instance(), &Theme::changed, this, [this] { update(); });
    if (auto* r = ReferenceController::instance()) connect(r, &ReferenceController::changed, this, [this] { update(); });
    connect(&App::get(), &App::trackSelected, this, [this] { update(); });
}

void SpectrumItem::tick() {
    if (!isVisible() || (++m_frame & 1)) return;
    if (m_spectrum.update(App::get().selectedTrack())) update();
}

void SpectrumItem::paint(QPainter* pp) {
    QPainter& p = *pp;
    const auto& t = Theme::c();
    const double w = width(), h = height();
    crisp::fill(p, QRectF(0, 0, w, h), t.field);
    p.setFont(Theme::uiFont(7));
    for (const auto& [f, label] : { std::pair(50.0, "50"), std::pair(100.0, "100"), std::pair(200.0, "200"), std::pair(500.0, "500"), std::pair(1000.0, "1k"), std::pair(2000.0, "2k"), std::pair(5000.0, "5k"), std::pair(10000.0, "10k") }) {
        const double x = std::log(f / kLow) / std::log(kHigh / kLow) * w;
        crisp::vline(p, x, 0, h - 12, t.gridMinor);
        p.setPen(t.textDim);
        p.drawText(QRectF(x - 16, h - 12, 32, 11), Qt::AlignCenter, QString::fromLatin1(label));
    }
    const double base = h - 13;
    QColor color = t.accent;
    { auto& pr = App::get().project(); auto g = pr.lock(); if (const Track* tr = pr.track(App::get().selectedTrack()); tr && tr->color.isValid()) color = tr->color; }
    auto curve = [&](const std::vector<float>& v) {
        QPainterPath path(QPointF(0, base - v[0] * (base - 4)));
        for (int b = 1; b < kBands; ++b) path.lineTo((b + 0.5) * w / kBands, base - v[size_t(b)] * (base - 4));
        path.lineTo(w, base - v.back() * (base - 4));
        return path;
    };
    p.setClipRect(QRectF(0, 0, w, base));
    QPainterPath area = curve(m_spectrum.level());
    area.lineTo(w, base);
    area.lineTo(0, base);
    area.closeSubpath();
    QColor fill = color;
    fill.setAlpha(80);
    p.fillPath(area, fill);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(color, 1.3));
    p.drawPath(curve(m_spectrum.level()));
    // On the master: the tone of the reference song, to see what the mix has more or less of
    if (const auto* r = ReferenceController::instance(); r && App::get().selectedTrack() == MASTER_ID)
        if (const auto tone = r->tone(); !tone.empty()) {
            p.setPen(QPen(t.text, 1.2, Qt::DashLine));
            p.drawPath(curve(tone));
            p.setPen(t.textDim);
            p.drawText(QRectF(4, 2, w - 8, 12), Qt::AlignRight | Qt::AlignTop, QStringLiteral("- - reference"));
        }
    QColor hold = t.text;
    hold.setAlpha(70);
    p.setPen(QPen(hold, 1));
    p.drawPath(curve(m_spectrum.hold()));
}

} // namespace halfstar
