#include "SplashScreen.h"
#include "Theme.h"

#include <QApplication>
#include <QFontMetricsF>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>

namespace halfstar {

static constexpr int W = 460, ART = 500, H = ART + 34;     // the picture, and a line of text under it

// Letters with the lines of the mascot: they are read on any desktop, dark or light
static void drawLabel(QPainter& p, const QRectF& box, Qt::Alignment align, const QFont& font, const QString& text) {
    const QFontMetricsF fm(font);
    const QString shown = fm.elidedText(text, Qt::ElideRight, box.width());
    const qreal width = fm.horizontalAdvance(shown);
    const qreal x = align & Qt::AlignHCenter ? box.center().x() - width / 2 : box.left();
    QPainterPath path;
    path.addText(QPointF(x, box.center().y() + (fm.ascent() - fm.descent()) / 2), font, shown);
    p.setRenderHint(QPainter::Antialiasing);
    p.strokePath(path, QPen(QColor(0x7d, 0x00, 0x4a), 5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.fillPath(path, QColor(0xff, 0xf4, 0xfb));
}

static void drawStatus(QPainter& p, const QString& status) {
    if (!status.isEmpty()) drawLabel(p, QRectF(12, ART + 4, W - 24, H - ART - 6), Qt::AlignHCenter, Theme::uiFont(9.5, QFont::DemiBold), status);
}

SplashScreen::SplashScreen() {
    setWindowFlag(Qt::WindowStaysOnTopHint, true);
    setWindowFlag(Qt::NoDropShadowWindowHint, true);
    setAttribute(Qt::WA_TranslucentBackground, true);
    const qreal dpr = QGuiApplication::primaryScreen() ? QGuiApplication::primaryScreen()->devicePixelRatio() : 1.0;
    setPixmap(render(QString(), dpr));
}

void SplashScreen::setStatus(const QString& text) {
    m_status = text;
    repaint();
    QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
}

void SplashScreen::drawContents(QPainter* p) { drawStatus(*p, m_status); }

QPixmap SplashScreen::render(const QString& status, qreal dpr) {
    QPixmap pm(QSize(W, H) * dpr);
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    // Reduced once, to the exact pixels of the screen
    const QImage art = QImage(QStringLiteral(":/icons/splash.png")).scaled(QSize(W, ART) * dpr, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    p.drawImage(QRectF(0, 0, W, ART), art);

    // On the line of "studio", at the left
    QString version = QStringLiteral(HALFSTAR_VERSION);
    if (const QString channel = QStringLiteral(HALFSTAR_CHANNEL); !channel.isEmpty()) version += QStringLiteral(" · ") + channel;
    drawLabel(p, QRectF(56, 465, 220, 30), Qt::AlignLeft, Theme::uiFont(11, QFont::Bold), version);
    drawStatus(p, status);
    return pm;
}

} // namespace halfstar
