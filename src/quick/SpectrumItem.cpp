#include "SpectrumItem.h"
#include "core/App.h"
#include "ui/Theme.h"
#include "ui/widgets/Meter.h"

#include <QPainterPath>
#include <cmath>
#include <complex>

namespace halfstar {

static constexpr int kBands = 120;
static constexpr double kLow = 25, kHigh = 20000;

static void fft(std::vector<std::complex<float>>& a) {
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1) {
        const std::complex<float> step = std::polar(1.f, -2.f * float(M_PI) / float(len));
        for (size_t i = 0; i < n; i += len) {
            std::complex<float> w(1.f);
            for (size_t k = 0; k < len / 2; ++k, w *= step) {
                const auto u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
            }
        }
    }
}

SpectrumItem::SpectrumItem(QQuickItem* parent) : CrispItem(parent), m_level(kBands, 0.f), m_hold(kBands, 0.f) {
    setAntialiasing(true);
    connect(&UiClock::instance(), &UiClock::tick, this, &SpectrumItem::tick);
    connect(&Theme::instance(), &Theme::changed, this, [this] { update(); });
    connect(&App::get(), &App::trackSelected, this, [this] { update(); });
}

void SpectrumItem::tick() {
    if (!isVisible() || (++m_frame & 1)) return;
    auto& engine = App::get().engine();
    engine.setScope(App::get().selectedTrack());
    std::vector<float> in(SIZE);
    engine.readScope(in.data(), SIZE);
    float peak = 0;
    for (float v : in) peak = std::max(peak, std::abs(v));
    if (peak < 1e-5f && m_quiet) return;
    std::vector<std::complex<float>> a(SIZE);
    for (int i = 0; i < SIZE; ++i) a[size_t(i)] = in[size_t(i)] * (0.5f - 0.5f * std::cos(2.f * float(M_PI) * float(i) / SIZE));
    fft(a);
    const double perBin = engine.sampleRate() / SIZE;
    bool any = false;
    for (int b = 0; b < kBands; ++b) {
        const double f0 = kLow * std::pow(kHigh / kLow, double(b) / kBands), f1 = kLow * std::pow(kHigh / kLow, double(b + 1) / kBands);
        const int from = std::clamp(int(f0 / perBin), 1, SIZE / 2 - 1), to = std::clamp(int(std::ceil(f1 / perBin)), from + 1, SIZE / 2);
        float m = 0;
        for (int i = from; i < to; ++i) m = std::max(m, std::abs(a[size_t(i)]));
        // -78 dB .. 0 dB, tilted 3 dB per octave as ears and mixes are
        const float db = 20.f * std::log10(m * 4.f / SIZE + 1e-9f) + 3.f * float(std::log2(f0 / 1000.0));
        const float v = std::clamp((db + 78.f) / 78.f, 0.f, 1.f);
        m_level[size_t(b)] = std::max(v, m_level[size_t(b)] - 0.03f);
        m_hold[size_t(b)] = std::max(m_level[size_t(b)], m_hold[size_t(b)] - 0.006f);
        any |= m_hold[size_t(b)] > 0.f;
    }
    m_quiet = !any;
    update();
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
    QPainterPath area = curve(m_level);
    area.lineTo(w, base);
    area.lineTo(0, base);
    area.closeSubpath();
    QColor fill = color;
    fill.setAlpha(80);
    p.fillPath(area, fill);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(color, 1.3));
    p.drawPath(curve(m_level));
    QColor hold = t.text;
    hold.setAlpha(70);
    p.setPen(QPen(hold, 1));
    p.drawPath(curve(m_hold));
}

} // namespace halfstar
