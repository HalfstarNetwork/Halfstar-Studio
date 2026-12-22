#include "StereoMeter.h"
#include "MeterFeed.h"
#include "core/App.h"
#include "ui/Theme.h"

#include <algorithm>
#include <cmath>

namespace halfstar {

StereoMeter::StereoMeter(QQuickItem* parent) : CrispItem(parent) {
    setAntialiasing(true);
    connect(&MeterFeed::instance(), &MeterFeed::fed, this, &StereoMeter::feed);
    connect(&MeterFeed::instance(), &MeterFeed::restarted, this, &StereoMeter::clear);
    connect(&Theme::instance(), &Theme::changed, this, [this] { update(); });
}

void StereoMeter::clear() {
    std::fill(m_light.begin(), m_light.end(), 0.f);
    m_ll = m_rr = m_lr = 0;
    m_correlation = m_balance = 0;
    m_silent = true;
    emit measured();
    update();
}

void StereoMeter::feed() {
    if (!isVisible()) return;
    const auto& fresh = MeterFeed::instance().fresh(0);
    if (fresh.empty()) return;
    const float rate = App::get().engine().sampleRate(), seconds = float(fresh.size()) / rate;
    const float fade = std::exp(-seconds / 0.18f);
    for (float& x : m_light) x *= fade;

    float peak = 0;
    double ll = 0, rr = 0, lr = 0;
    for (const auto& s : fresh) {
        peak = std::max({ peak, std::abs(s.left), std::abs(s.right) });
        ll += double(s.left) * s.left;
        rr += double(s.right) * s.right;
        lr += double(s.left) * s.right;
    }
    // The picture fills its place, whatever the level of the track
    m_peak = std::max({ peak, m_peak * std::exp(-seconds / 1.5f), 0.003f });
    const double keep = std::exp(-double(seconds) / 0.4);
    const auto smooth = [&](double& to, double sum) { to = to * keep + sum / double(fresh.size()) * (1 - keep); };
    smooth(m_ll, ll);
    smooth(m_rr, rr);
    smooth(m_lr, lr);
    m_silent = m_ll + m_rr < 1e-9;
    m_correlation = m_silent ? 0 : m_ll < 1e-12 || m_rr < 1e-12 ? 0 : std::clamp(m_lr / std::sqrt(m_ll * m_rr), -1.0, 1.0);
    m_balance = m_silent ? 0 : (std::sqrt(m_rr) - std::sqrt(m_ll)) / (std::sqrt(m_rr) + std::sqrt(m_ll));

    const float scale = 0.5f / m_peak * float(SIDE) * 0.49f;
    const float more = std::min(1.f, 220.f / float(fresh.size()));
    for (const auto& s : fresh) {
        const int x = int(float(SIDE) * 0.5f + (s.right - s.left) * scale), y = int(float(SIDE) * 0.5f - (s.left + s.right) * scale);
        if (x < 0 || y < 0 || x >= SIDE || y >= SIDE || (std::abs(s.left) + std::abs(s.right)) < 1e-6f) continue;
        float& light = m_light[size_t(y * SIDE + x)];
        light = std::min(1.f, light + more);
    }
    emit measured();
    update();
}

void StereoMeter::paint(QPainter* p) {
    const auto& t = Theme::c();
    const QRectF all(0, 0, width(), height());
    crisp::fill(*p, all, t.field);
    const double side = std::min(width(), height()) - 8;
    const QRectF box((width() - side) / 2, (height() - side) / 2, side, side);
    const QPointF c = box.center();
    p->setRenderHint(QPainter::Antialiasing);
    p->setPen(QPen(t.gridMajor, 1));
    p->setBrush(Qt::NoBrush);
    const double r = side / 2;
    p->drawPolygon(QPolygonF { { c.x(), c.y() - r }, { c.x() + r, c.y() }, { c.x(), c.y() + r }, { c.x() - r, c.y() } });
    p->setPen(QPen(t.gridMinor, 1));
    p->drawLine(QPointF(c.x(), c.y() - r), QPointF(c.x(), c.y() + r));
    p->drawLine(QPointF(c.x() - r, c.y()), QPointF(c.x() + r, c.y()));
    p->drawLine(QPointF(c.x() - r / 2, c.y() - r / 2), QPointF(c.x() + r / 2, c.y() + r / 2));
    p->drawLine(QPointF(c.x() + r / 2, c.y() - r / 2), QPointF(c.x() - r / 2, c.y() + r / 2));

    const QColor color = MeterFeed::instance().color(0);
    QImage image(SIDE, SIDE, QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < SIDE; ++y) {
        auto* line = reinterpret_cast<QRgb*>(image.scanLine(y));
        for (int x = 0; x < SIDE; ++x) {
            const float light = m_light[size_t(y * SIDE + x)];
            line[x] = light < 0.01f ? 0 : qPremultiply(qRgba(color.red(), color.green(), color.blue(), int(255 * std::pow(light, 0.6f))));
        }
    }
    p->setRenderHint(QPainter::SmoothPixmapTransform);
    p->drawImage(box, image);

    p->setPen(t.textDim);
    p->setFont(Theme::uiFont(8));
    p->drawText(QRectF(c.x() - r / 2 - 26, c.y() - r / 2 - 18, 20, 14), Qt::AlignRight, QStringLiteral("L"));
    p->drawText(QRectF(c.x() + r / 2 + 6, c.y() - r / 2 - 18, 20, 14), Qt::AlignLeft, QStringLiteral("R"));
}

} // namespace halfstar
