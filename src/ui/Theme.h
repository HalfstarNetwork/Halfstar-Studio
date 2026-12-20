#pragma once
// Thèmes visuels. Les widgets dessinés à la main lisent leurs couleurs ici ;
// le reste de l'interface utilise la feuille de style générée.
#include <QColor>
#include <QObject>
#include <QString>
#include <QStringList>

namespace halfstar {

struct ThemeColors {
    QString name;
    bool dark = true;
    QColor window;     // fond de l'application
    QColor panel;      // fond des panneaux
    QColor panelAlt;   // lignes alternées, zones secondaires
    QColor raised;     // boutons, champs
    QColor border;
    QColor text;
    QColor textDim;
    QColor accent;     // couleur principale (lecture, sélection)
    QColor accent2;    // couleur secondaire (enregistrement, alertes)
    QColor gridMajor;
    QColor gridMinor;
    QColor stepOff;
    QColor stepOffAlt; // pas sur les temps forts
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
