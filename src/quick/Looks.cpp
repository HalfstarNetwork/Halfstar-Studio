#include "Looks.h"
#include "core/App.h"
#include "ui/Theme.h"

#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QSettings>
#include <QUrl>

namespace halfstar {

static Look fromSpec(const StyleSpec& s) {
    Look l;
    l.glass = s.glass;
    l.name = s.name;
    l.knob = s.knob;
    l.fader = s.fader;
    l.slider = s.slider;
    l.icons = s.icons.isEmpty() ? s.knob : s.icons;
    l.knobCap = QColor(s.knobCap);
    l.knobSkirt = QColor(s.knobSkirt);
    l.knobIndicator = QColor(s.knobIndicator);
    l.faderCap = QColor(s.faderCap);
    const QList<QPair<const char*, QString>> colors = {
        { "accent", s.accent }, { "window", s.window }, { "panel", s.panel }, { "panelAlt", s.panelAlt }, { "field", s.field },
        { "border", s.border }, { "text", s.text }, { "textDim", s.textDim }, { "control", s.control }, { "menu", s.menu } };
    for (const auto& [k, c] : colors) if (QColor(c).isValid()) l.colors.insert(QString::fromLatin1(k), QColor(c));
    return l;
}

static constexpr const char* USUAL = "Analog";      // for who has not chosen

static Look builtIn(const QString& name) {
    Look l;
    l.name = name;
    if (name == QStringLiteral("Analog")) l.knob = l.fader = l.slider = l.icons = QStringLiteral("analog");
    l.glass = name == QStringLiteral("Glass");
    return l;
}

LookManager::LookManager(QObject* parent) : QObject(parent), m_engine(new QQmlEngine(this)) {
    // style files are loaded in their own small engine (they only declare data)
    reload();
}

QString LookManager::stylesDir() { return App::userDir() + QStringLiteral("/Styles"); }
QString LookManager::current() const { return Theme::look().name; }
QString LookManager::slider() const { return Theme::look().slider; }
bool LookManager::glass() const { return Theme::look().glass; }
bool LookManager::relief() const { return Theme::look().analogIcons(); }

bool LookManager::loadFile(const QString& file, StyleSpec& out, QString* err) const {
    QQmlComponent comp(m_engine, QUrl::fromLocalFile(file), QQmlComponent::PreferSynchronous);
    QObject* obj = comp.create();
    auto* spec = qobject_cast<StyleSpec*>(obj);
    if (!spec) {
        if (err) *err = comp.isError() ? comp.errorString().trimmed() : QStringLiteral("The file does not declare a Style { } object.");
        delete obj;
        return false;
    }
    out.name = spec->name.isEmpty() ? QFileInfo(file).completeBaseName() : spec->name;
    out.description = spec->description;
    out.knob = spec->knob; out.fader = spec->fader; out.slider = spec->slider; out.icons = spec->icons;
    out.knobCap = spec->knobCap; out.knobSkirt = spec->knobSkirt; out.knobIndicator = spec->knobIndicator; out.faderCap = spec->faderCap;
    out.accent = spec->accent; out.window = spec->window; out.panel = spec->panel; out.panelAlt = spec->panelAlt;
    out.field = spec->field; out.border = spec->border; out.text = spec->text; out.textDim = spec->textDim;
    out.control = spec->control; out.menu = spec->menu;
    out.glass = spec->glass;
    delete obj;
    return true;
}

void LookManager::reload() {
    m_styles = {
        QVariantMap { { "name", "Analog" }, { "description", "Metal knobs, console faders, buttons and icons in relief, like real studio gear." }, { "file", "" }, { "builtIn", true } },
        QVariantMap { { "name", "Modern" }, { "description", "Flat controls, clean and quiet." }, { "file", "" }, { "builtIn", true } },
        QVariantMap { { "name", "Glass" }, { "description", "Rounder controls and translucent menus, like macOS 26." }, { "file", "" }, { "builtIn", true } },
    };
    QDir().mkpath(stylesDir());
    for (const QFileInfo& fi : QDir(stylesDir()).entryInfoList({ "*.qml" }, QDir::Files, QDir::Name)) {
        StyleSpec spec;
        QString err;
        if (!loadFile(fi.absoluteFilePath(), spec, &err)) {
            m_styles << QVariantMap { { "name", fi.completeBaseName() }, { "description", QStringLiteral("Error: ") + err },
                                      { "file", fi.absoluteFilePath() }, { "builtIn", false }, { "broken", true } };
            continue;
        }
        m_styles << QVariantMap { { "name", spec.name }, { "description", spec.description }, { "file", fi.absoluteFilePath() },
                                  { "builtIn", false } };
    }
    emit listChanged();
    // Before Analog was the usual style, Modern was written down for those who had chosen nothing
    QSettings s;
    const QString kept = s.value("ui/style").toString();
    apply(kept.isEmpty() || (kept == QStringLiteral("Modern") && !s.contains("ui/styleChosen")) ? QString::fromLatin1(USUAL) : kept);
}

void LookManager::setStyle(const QString& name) {
    apply(name);
    QSettings s;
    s.setValue("ui/style", Theme::look().name);
    s.setValue("ui/styleChosen", true);
}

void LookManager::apply(const QString& name) {
    Look look = builtIn(QString::fromLatin1(USUAL));
    for (const QVariant& v : m_styles) {
        const QVariantMap m = v.toMap();
        if (m.value("name").toString() != name || m.value("broken").toBool()) continue;
        if (m.value("builtIn").toBool()) look = builtIn(name);
        else {
            StyleSpec spec;
            if (loadFile(m.value("file").toString(), spec, nullptr)) look = fromSpec(spec);
        }
        break;
    }
    Theme::instance().setLook(look);
    emit changed();
}

QString LookManager::importStyle() {
    const QString f = QFileDialog::getOpenFileName(nullptr, QStringLiteral("Import a style"), QString(), QStringLiteral("Halfstar style (*.qml)"));
    if (f.isEmpty()) return {};
    StyleSpec spec;
    QString err;
    if (!loadFile(f, spec, &err)) return QStringLiteral("This file is not a valid style:\n%1").arg(err);
    QDir().mkpath(stylesDir());
    const QString dest = QDir(stylesDir()).filePath(QFileInfo(f).fileName());
    if (QFileInfo(f).absoluteFilePath() != QFileInfo(dest).absoluteFilePath()) {
        QFile::remove(dest);
        if (!QFile::copy(f, dest)) return QStringLiteral("Could not copy the file to %1").arg(stylesDir());
    }
    QSettings().setValue("ui/style", spec.name);
    reload();
    return {};
}

QString LookManager::createStyle() {
    QDir().mkpath(stylesDir());
    QString path;
    for (int i = 1;; ++i) {
        path = QDir(stylesDir()).filePath(i == 1 ? QStringLiteral("My style.qml") : QStringLiteral("My style %1.qml").arg(i));
        if (!QFileInfo::exists(path)) break;
    }
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) return QStringLiteral("Could not write %1").arg(path);
    const QString name = QFileInfo(path).completeBaseName();
    f.write(QStringLiteral(R"(// A Halfstar Studio style. Change the values, save, then press "Reload" in
// Settings > Appearance. Remove a line to keep the default colour.
import Halfstar.Style 1.0

Style {
    name: "%1"
    description: "Analog knobs and faders with a warm orange accent"

    // "flat" (modern) or "analog" (like real hardware)
    knob: "analog"
    fader: "analog"
    slider: "analog"
    icons: "analog"           // the buttons too

    // Knobs and faders
    knobCap: "#26272b"        // top of the knob
    knobSkirt: "#b9bcc2"      // metal ring around it
    knobIndicator: "#f4f4f2"  // pointer line
    faderCap: "#8e9197"

    // Interface colours (optional)
    accent: "#ff9f1a"
    // window: "#18181b"
    // panel: "#1f1f23"
    // text: "#ececef"
}
)").arg(name).toUtf8());
    f.close();
    reload();
    QDesktopServices::openUrl(QUrl::fromLocalFile(path));
    return {};
}

void LookManager::openFolder() {
    QDir().mkpath(stylesDir());
    QDesktopServices::openUrl(QUrl::fromLocalFile(stylesDir()));
}

} // namespace halfstar
