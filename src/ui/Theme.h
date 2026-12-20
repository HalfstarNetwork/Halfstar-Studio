#pragma once
// Visual themes. Custom-painted widgets read their colors here; the rest of
// the UI uses the generated style sheet.
#include <QColor>
#include <QObject>
#include <QString>
#include <QStringList>

namespace halfstar {

struct ThemeColors {
    QString name;
    bool dark = true;
    QColor window;     // application background
    QColor panel;      // panel background
    QColor panelAlt;   // alternate rows, secondary areas
    QColor raised;     // buttons, fields
    QColor border;
    QColor text;
    QColor textDim;
    QColor accent;     // main accent (playback, selection)
    QColor accent2;    // secondary accent
    QColor gridMajor;
    QColor gridMinor;
    QColor stepOff;
    QColor stepOffAlt; // steps on strong beats
    QColor meterLow, meterMid, meterHigh;
};

class Theme : public QObject {
    Q_OBJECT
public:
    static Theme& instance();
    static const ThemeColors& c() { return instance().m_colors; }
    QStringList names() const;
    QString current() const { return m_colors.name; }
    void apply(const QString& name);
    QString styleSheet() const;

signals:
    void changed();

private:
    ThemeColors m_colors;
};

} // namespace halfstar
