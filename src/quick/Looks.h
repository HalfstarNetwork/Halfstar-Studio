#pragma once
// Looks (styles): built-in "Modern", "Analog" and "Glass", plus the user's own styles,
// written as small .qml files in Music/Halfstar Studio/Styles:
//
//     import Halfstar.Style 1.0
//     Style {
//         name: "Night console"
//         knob: "analog"; fader: "analog"; slider: "analog"
//         knobCap: "#1e2a3a"; accent: "#ff9f1a"
//     }
#include <QColor>
#include <QObject>
#include <QVariantList>

class QQmlEngine;

namespace halfstar {

// The object a style file declares (QML type "Style")
class StyleSpec : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString name MEMBER name)
    Q_PROPERTY(QString description MEMBER description)
    Q_PROPERTY(QString knob MEMBER knob)          // "flat" | "analog"
    Q_PROPERTY(QString fader MEMBER fader)
    Q_PROPERTY(QString slider MEMBER slider)
    Q_PROPERTY(QString icons MEMBER icons)        // and the relief of the buttons. Not said: as the knobs
    Q_PROPERTY(QString knobCap MEMBER knobCap)
    Q_PROPERTY(QString knobSkirt MEMBER knobSkirt)
    Q_PROPERTY(QString knobIndicator MEMBER knobIndicator)
    Q_PROPERTY(QString faderCap MEMBER faderCap)
    Q_PROPERTY(bool glass MEMBER glass)           // rounder controls, translucent menus and windows
    // palette overrides (leave unset to keep the light/dark colours)
    Q_PROPERTY(QString accent MEMBER accent)
    Q_PROPERTY(QString window MEMBER window)
    Q_PROPERTY(QString panel MEMBER panel)
    Q_PROPERTY(QString panelAlt MEMBER panelAlt)
    Q_PROPERTY(QString field MEMBER field)
    Q_PROPERTY(QString border MEMBER border)
    Q_PROPERTY(QString text MEMBER text)
    Q_PROPERTY(QString textDim MEMBER textDim)
    Q_PROPERTY(QString control MEMBER control)
    Q_PROPERTY(QString menu MEMBER menu)
public:
    using QObject::QObject;
    QString name, description;
    QString knob = QStringLiteral("flat"), fader = QStringLiteral("flat"), slider = QStringLiteral("flat");
    // colours are written as text ("#ff9f1a", "orange"): style files need no other import
    QString icons;
    QString knobCap, knobSkirt, knobIndicator, faderCap;
    bool glass = false;
    QString accent, window, panel, panelAlt, field, border, text, textDim, control, menu;
};

// QML singleton "Looks": lists, applies and imports styles
class LookManager : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString current READ current NOTIFY changed)
    Q_PROPERTY(QString slider READ slider NOTIFY changed)          // how HSlider draws: "flat" | "analog"
    Q_PROPERTY(bool glass READ glass NOTIFY changed)
    Q_PROPERTY(bool relief READ relief NOTIFY changed)             // icons and buttons of the Analog style
    Q_PROPERTY(QVariantList styles READ styles NOTIFY listChanged)  // [{name, description, file, builtIn}]
public:
    explicit LookManager(QObject* parent = nullptr);
    QString current() const;
    QString slider() const;
    bool glass() const;
    bool relief() const;
    QVariantList styles() const { return m_styles; }

    static QString stylesDir();
    Q_INVOKABLE void setStyle(const QString& name);
    Q_INVOKABLE QString importStyle();        // file dialog; returns an error message or ""
    Q_INVOKABLE QString createStyle();        // writes an example file and opens it; error or ""
    Q_INVOKABLE void openFolder();
    Q_INVOKABLE void reload();                // rescans the folder, re-applies the current style

signals:
    void changed();
    void listChanged();

private:
    void apply(const QString& name);        // without keeping it as the choice of the user
    bool loadFile(const QString& file, StyleSpec& out, QString* err) const;
    QQmlEngine* m_engine;
    QVariantList m_styles;
};

} // namespace halfstar
