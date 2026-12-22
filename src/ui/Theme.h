#pragma once
// Design system: color tokens, typography and the generated style sheet.
// Custom-painted widgets read their colors from Theme::c(); every other widget
// is styled through the global style sheet.
#include <QColor>
#include <QFont>
#include <QLinearGradient>
#include <QMap>
#include <QObject>
#include <QString>
#include <QStringList>
#include <memory>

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
    QColor control;     // push buttons, pop-up buttons (macOS-like filled controls)
    QColor controlHover;
    QColor menu;        // floating menus and pop-up lists
    QColor selection;   // selected row (accent-tinted)
};

// A "look" on top of the light/dark palette: how knobs, faders and sliders are
// drawn (flat or analog, like real hardware) and optional colour overrides.
// Built-in looks: "Modern" (flat), "Analog" and "Glass"; users add their own as .qml files.
struct Look {
    QString name = QStringLiteral("Modern");
    QString knob = QStringLiteral("flat");     // "flat" or "analog"
    QString fader = QStringLiteral("flat");
    QString slider = QStringLiteral("flat");
    QString icons = QStringLiteral("flat");
    QColor knobCap, knobSkirt, knobIndicator, faderCap;   // invalid = default of the look
    QMap<QString, QColor> colors;                         // palette overrides: "accent", "panel", "window"...
    bool glass = false;                                   // rounder controls, translucent menus and windows
    bool analogKnob() const { return knob == QStringLiteral("analog"); }
    bool analogIcons() const { return icons == QStringLiteral("analog"); }     // objects of a studio, buttons in relief
    bool analogFader() const { return fader == QStringLiteral("analog"); }
};

class Theme : public QObject {
    Q_OBJECT
public:
    static Theme& instance();
    static const ThemeColors& c() { return instance().m_colors; }
    // Black or white, whichever reads on this colour
    static QColor inkOn(const QColor& c) { return c.red() * 299 + c.green() * 587 + c.blue() * 114 > 140000 ? QColor(0x1b, 0x1c, 0x1f) : QColor(255, 255, 255); }
    static const Look& look() { return instance().m_look; }
    void setLook(const Look& look);

    // "Dark", "Light" or "System"
    QStringList modes() const { return { QStringLiteral("Dark"), QStringLiteral("Light"), QStringLiteral("System") }; }
    QString mode() const { return m_mode; }
    void apply(const QString& mode);

    static bool systemIsDark();

    // Accent colour ("Blue", "Purple", "Pink", "Red", "Orange", "Green", "Graphite", "Halfstar")
    static QStringList accents();
    static QColor accentColor(const QString& name, bool dark);
    QString accent() const { return m_accent; }
    void setAccent(const QString& name);

    // UI font: "Inter" (bundled, macOS-like) or "System"; size in points
    static QStringList fontChoices() { return { QStringLiteral("Inter"), QStringLiteral("System") }; }
    void setFont(const QString& family, qreal pointSize);
    static qreal baseFontSize();

    // Interface scale (applied at start-up, before the application object exists)
    static void applyScaleSetting();
    // Brand gradient (yellow → pink → violet): only for the logo artwork
    static QLinearGradient brandGradient(qreal x0, qreal x1);
    static QFont uiFont(qreal pt = 9.5, int weight = QFont::Normal);   // pt is relative to 9.5 (scaled with the font-size setting)
    static QFont monoFont(qreal pt = 9.5, int weight = QFont::Medium);
    static QFont displayFont(qreal pt = 14, int weight = QFont::DemiBold);
    // Native title bar colors matching the theme (Windows 10/11)
    static void styleWindow(QWidget* w);

signals:
    void changed();

private:
    void loadFonts();
    struct Fonts;
    static const Fonts& fonts();
    std::shared_ptr<const Fonts> m_fonts;
    QString styleSheet() const;
    ThemeColors m_colors;
    Look m_look;
    QString m_mode = QStringLiteral("System");
    QString m_accent = QStringLiteral("Blue");
    bool m_fontsLoaded = false;
};

} // namespace halfstar
