#pragma once
// Design system: color tokens, typography and the generated style sheet.
// Custom-painted widgets read their colors from Theme::c(); every other widget
// is styled through the global style sheet.
#include <QColor>
#include <QFont>
#include <QLinearGradient>
#include <QObject>
#include <QString>
#include <QStringList>

class QWidget;

namespace halfstar {

struct ThemeColors {
    QString name;
    bool dark = true;
    QColor window;      // application background (behind the panels)
    QColor panel;       // panel surfaces
    QColor panelAlt;    // secondary surfaces, alternate rows
    QColor raised;      // buttons and cards
    QColor hover;       // hovered controls
    QColor field;       // text fields, wells, screens
    QColor border;      // hairlines
    QColor text;
    QColor textDim;
    QColor accent;      // selection, focus, playhead (Halfstar pink)
    QColor accent2;     // secondary accent (Halfstar violet)
    QColor accentWarm;  // tertiary accent (Halfstar yellow)
    QColor gridMajor;
    QColor gridMinor;
    QColor stepOff;
    QColor stepOffAlt;  // steps on strong beats
    QColor meterLow, meterMid, meterHigh;
};

class Theme : public QObject {
    Q_OBJECT
public:
    static Theme& instance();
    static const ThemeColors& c() { return instance().m_colors; }

    // "Dark", "Light" or "System"
    QStringList modes() const { return { QStringLiteral("Dark"), QStringLiteral("Light"), QStringLiteral("System") }; }
    QString mode() const { return m_mode; }
    void apply(const QString& mode);

    static bool systemIsDark();
    // Brand gradient (yellow → pink → violet): only for the logo artwork
    static QLinearGradient brandGradient(qreal x0, qreal x1);
    static QFont uiFont(qreal pt = 9.5, int weight = QFont::Normal);
    static QFont monoFont(qreal pt = 9.5, int weight = QFont::Medium);
    static QFont displayFont(qreal pt = 14, int weight = QFont::DemiBold);
    // Native title bar colors matching the theme (Windows 10/11)
    static void styleWindow(QWidget* w);

signals:
    void changed();

private:
    void loadFonts();
    QString styleSheet() const;
    ThemeColors m_colors;
    QString m_mode = QStringLiteral("System");
    bool m_fontsLoaded = false;
};

} // namespace halfstar
