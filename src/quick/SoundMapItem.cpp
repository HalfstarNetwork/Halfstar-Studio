#include "SoundMapItem.h"
#include "ui/Cursors.h"
#include "Hints.h"
#include "audio/Sample.h"
#include "core/App.h"
#include "ui/Theme.h"
#include "ui/widgets/Meter.h"

#include <QMouseEvent>
#include <algorithm>
#include <cmath>

namespace halfstar {

static constexpr double MARGIN = 8;

SoundMapItem::SoundMapItem(QQuickItem* parent) : CrispItem(parent) {
    setAcceptedMouseButtons(Qt::LeftButton);
    setAcceptHoverEvents(true);
    setCursor(cursors::of(cursors::Kind::SizeH));
    connect(this, &SoundMapItem::sourceChanged, this, [this] { m_valid = false; refresh(); });
    connect(&UiClock::instance(), &UiClock::tick, this, [this] { if (isVisible()) refresh(); });    // knobs, automation, undo
    connect(&Theme::instance(), &Theme::changed, this, [this] { update(); });
}

void SoundMapItem::refresh() {
    QString path;
    QColor color;
    float place = 0, around = 0;
    {
        auto& p = App::get().project();
        auto g = p.lock();
        const Track* t = m_track > 0 ? p.track(m_track) : nullptr;
        if (!t || m_position < 0 || size_t(m_position) >= t->params.size()) return;
        path = t->samplePath;
        color = t->color;
        place = t->params[size_t(m_position)];
        if (m_spread >= 0 && size_t(m_spread) < t->params.size()) around = t->params[size_t(m_spread)];
    }
    if (m_valid && path == m_path && color == m_color && place == m_place && around == m_around) return;
    m_path = path;
    m_color = color;
    m_place = place;
    m_around = around;
    m_valid = true;
    update();
}

void SoundMapItem::moveTo(double x) {
    auto& p = App::get().project();
    {
        auto g = p.lock();
        const ParamRef r = resolveParam(p, QStringLiteral("tr/%1/p/%2").arg(m_track).arg(m_position));
        r.setNorm(float(std::clamp((x - MARGIN) / std::max(1.0, width() - 2 * MARGIN), 0.0, 1.0)));
    }
    refresh();
}
void SoundMapItem::mousePressEvent(QMouseEvent* e) { Hints::instance()->leave(this); moveTo(e->position().x()); }
void SoundMapItem::mouseMoveEvent(QMouseEvent* e) { moveTo(e->position().x()); }
void SoundMapItem::mouseReleaseEvent(QMouseEvent*) { App::get().commit(QStringLiteral("Adjust Position")); }
void SoundMapItem::hoverEnterEvent(QHoverEvent*) { Hints::instance()->enter(this, QStringLiteral("Place in the sound\nWhere the grains are taken from, and how far around. Click or drag to move it")); }
void SoundMapItem::hoverLeaveEvent(QHoverEvent*) { Hints::instance()->leave(this); }

void SoundMapItem::paint(QPainter* pp) {
    QPainter& p = *pp;
    const auto& t = Theme::c();
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(t.border);
    p.setBrush(t.window);
    p.drawRoundedRect(QRectF(0.5, 0.5, width() - 1, height() - 1), 8, 8);
    p.setRenderHint(QPainter::Antialiasing, false);
    const QRectF a(MARGIN, MARGIN, std::max(1.0, width() - 2 * MARGIN), std::max(1.0, height() - 2 * MARGIN));
    const SamplePtr sound = m_path.isEmpty() ? nullptr : SampleCache::instance().get(m_path);
    const double x = a.left() + double(m_place) * a.width();
    if (sound && !sound->peaks.empty()) {
        // What the grains can reach
        const double around = double(m_around) / std::max(0.001, sound->seconds()) * a.width();
        QColor band = t.accent;
        band.setAlpha(40);
        const double from = std::max(a.left(), x - around), to = std::min(a.right(), x + around);
        crisp::fill(p, QRectF(from, a.top(), std::max(1.0, to - from), a.height()), band);
        const auto& peaks = sound->peaks;
        const double middle = a.center().y();
        const QColor color = m_color.isValid() ? m_color : t.accent;
        for (int i = 0; i < int(a.width()); ++i) {
            const size_t k0 = size_t(double(i) / a.width() * double(peaks.size())), k1 = std::min(peaks.size(), std::max(k0 + 1, size_t(double(i + 1) / a.width() * double(peaks.size()))));
            float high = 0;
            for (size_t k = k0; k < k1; ++k) high = std::max(high, peaks[k]);
            const double h = std::max(0.5, std::min(1.0, double(high)) * a.height() * 0.48);
            crisp::vline(p, a.left() + i, middle - h, middle + h, color);
        }
    } else {
        p.setPen(t.textDim);
        p.setFont(Theme::uiFont());
        p.drawText(a.adjusted(6, 4, -6, -4), Qt::AlignLeft | Qt::AlignTop, m_path.isEmpty() ? QStringLiteral("Drop a sound here. Until then, a choir plays") : QStringLiteral("The sound is missing"));
    }
    crisp::fill(p, QRectF(x - 1, a.top() - 3, 2, a.height() + 6), t.accent);
}

} // namespace halfstar
