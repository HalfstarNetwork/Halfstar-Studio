#pragma once
// Startup splash: the mascot alone on the desktop, without a window around it.
// The picture is made by tools/branding/make_art.py
#include <QSplashScreen>

namespace halfstar {

class SplashScreen : public QSplashScreen {
    Q_OBJECT
public:
    SplashScreen();
    void open();                                // shown at once, before the loading starts
    static QPixmap render(qreal dpr = 2.0);

protected:
    void mousePressEvent(QMouseEvent*) override {} // stays until the main window is ready
};

} // namespace halfstar
