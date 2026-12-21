#include "SplashScreen.h"

#include <QApplication>
#include <QImage>
#include <QScreen>

namespace halfstar {

static constexpr int HEIGHT = 440;

SplashScreen::SplashScreen() {
    setWindowFlag(Qt::WindowStaysOnTopHint, true);
    setWindowFlag(Qt::NoDropShadowWindowHint, true);
    setAttribute(Qt::WA_TranslucentBackground, true);
    setPixmap(render(QGuiApplication::primaryScreen() ? QGuiApplication::primaryScreen()->devicePixelRatio() : 1.0));
}

void SplashScreen::open() {
    show();
    repaint();
    QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
}

QPixmap SplashScreen::render(qreal dpr) {
    // Reduced once, to the exact pixels of the screen
    QPixmap pm = QPixmap::fromImage(QImage(QStringLiteral(":/icons/splash.png")).scaledToHeight(qRound(HEIGHT * dpr), Qt::SmoothTransformation));
    pm.setDevicePixelRatio(dpr);
    return pm;
}

} // namespace halfstar
