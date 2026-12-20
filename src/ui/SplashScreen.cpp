#include "SplashScreen.h"
#include "Theme.h"

#include <QApplication>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>

namespace halfstar {

static constexpr int W = 620, H = 360;

SplashScreen::SplashScreen() {
    const qreal dpr = QGuiApplication::primaryScreen() ? QGuiApplication::primaryScreen()->devicePixelRatio() : 1.0;
    setPixmap(render(QString(), dpr));
    setWindowFlag(Qt::WindowStaysOnTopHint, true);
    setAttribute(Qt::WA_TranslucentBackground, true);
}

void SplashScreen::setStatus(const QString& text) {
    m_status = text;
    repaint();
    QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
}

void SplashScreen::drawContents(QPainter* p) {
    // Status line, drawn over the static artwork
    const QColor dim(243, 239, 232, 140);
    p->setPen(dim);
    p->setFont(Theme::uiFont(8.5));
    p->drawText(QRect(36, H - 62, W - 72, 18), Qt::AlignLeft | Qt::AlignVCenter, m_status);
}

QPixmap SplashScreen::render(const QString& status, qreal dpr) {
    QPixmap pm(QSize(W, H) * dpr);
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);

    // Soft rounded card in the warm dark palette
    QPainterPath card;
    card.addRoundedRect(QRectF(0.5, 0.5, W - 1, H - 1), 18, 18);
    QLinearGradient bg(0, 0, 0, H);
    bg.setColorAt(0, QColor(0x1d, 0x1b, 0x21));
    bg.setColorAt(1, QColor(0x12, 0x11, 0x15));
    p.fillPath(card, bg);
    p.save();
    p.setClipPath(card);
    // Brand glow in the top-right corner
    QRadialGradient glow(QPointF(W - 60, -20), 330);
    QColor a(0xff, 0x5f, 0x8f, 70), b(0x9a, 0x6b, 0xff, 30);
    glow.setColorAt(0, a);
    glow.setColorAt(0.5, b);
    glow.setColorAt(1, Qt::transparent);
    p.fillRect(QRectF(0, 0, W, H), glow);
    p.restore();
    p.setPen(QPen(QColor(255, 255, 255, 22), 1));
    p.drawPath(card);

    // Logo (wordmark with "studio")
    QPixmap logo(QStringLiteral(":/icons/logo-light.png"));
    if (!logo.isNull()) {
        const QSize sz = logo.size().scaled(QSize(260, 90), Qt::KeepAspectRatio);
        p.drawPixmap(QRect(QPoint(36, 48), sz), logo);
    }

    // Version and channel pill
    p.setFont(Theme::uiFont(10.5, QFont::DemiBold));
    p.setPen(QColor(0xf3, 0xef, 0xe8));
    const QString version = QStringLiteral("Version %1").arg(QStringLiteral(HALFSTAR_VERSION));
    p.drawText(QPointF(38, 178), version);
    const QString channel = QStringLiteral(HALFSTAR_CHANNEL);
    if (!channel.isEmpty()) {
        const int x = 38 + QFontMetrics(p.font()).horizontalAdvance(version) + 10;
        p.setFont(Theme::uiFont(7.5, QFont::Bold));
        const int w = QFontMetrics(p.font()).horizontalAdvance(channel.toUpper()) + 16;
        QRectF pill(x, 165, w, 18);
        p.setPen(Qt::NoPen);
        p.setBrush(Theme::brandGradient(pill.left(), pill.right()));
        p.drawRoundedRect(pill, 9, 9);
        p.setPen(Qt::white);
        p.drawText(pill, Qt::AlignCenter, channel.toUpper());
    }

    p.setFont(Theme::uiFont(9.5));
    p.setPen(QColor(243, 239, 232, 175));
    p.drawText(QRectF(38, 196, W - 76, 40), Qt::TextWordWrap,
               QStringLiteral("A free and open source music workstation for every genre."));

    // Footer: credits
    p.setPen(QPen(QColor(255, 255, 255, 18), 1));
    p.drawLine(QPointF(36, H - 44), QPointF(W - 36, H - 44));
    p.setFont(Theme::uiFont(8));
    p.setPen(QColor(243, 239, 232, 120));
    p.drawText(QRectF(36, H - 40, W - 72, 26), Qt::AlignLeft | Qt::AlignVCenter,
               QStringLiteral("Open source · Apache License 2.0"));
    p.drawText(QRectF(36, H - 40, W - 72, 26), Qt::AlignRight | Qt::AlignVCenter,
               QStringLiteral("Brought to you by Halfstar Network · halfstar-app.com"));

    if (!status.isEmpty()) {
        p.setFont(Theme::uiFont(8.5));
        p.setPen(QColor(243, 239, 232, 140));
        p.drawText(QRect(36, H - 62, W - 72, 18), Qt::AlignLeft | Qt::AlignVCenter, status);
    }
    return pm;
}

} // namespace halfstar
