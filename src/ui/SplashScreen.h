#pragma once
// Startup splash: the mascot and the wordmark alone on the desktop, without a window around them,
// with the version and what is being loaded. The picture is made by tools/branding/make_art.py
#include <QSplashScreen>

namespace halfstar {

class SplashScreen : public QSplashScreen {
    Q_OBJECT
public:
    SplashScreen();
    void setStatus(const QString& text);
    static QPixmap render(const QString& status, qreal dpr = 2.0);

protected:
    void drawContents(QPainter* p) override;
    void mousePressEvent(QMouseEvent*) override {} // stays until the main window is ready

private:
    QString m_status;
};

} // namespace halfstar
