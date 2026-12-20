#pragma once
// Startup splash: Halfstar logo, version and channel, loading status, and the
// open source / Halfstar Network credits.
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
