#include "Theme.h"

#include <QApplication>
#include <QPalette>
#include <QSettings>
#include <vector>

namespace halfstar {

static std::vector<ThemeColors> buildThemes() {
    std::vector<ThemeColors> t;
    auto mk = [](const char* name, bool dark, const char* window, const char* panel, const char* panelAlt,
                 const char* raised, const char* border, const char* text, const char* textDim,
                 const char* accent, const char* accent2) {
        ThemeColors c;
        c.name = QString::fromUtf8(name); c.dark = dark;
        c.window = QColor(window); c.panel = QColor(panel); c.panelAlt = QColor(panelAlt);
        c.raised = QColor(raised); c.border = QColor(border); c.text = QColor(text); c.textDim = QColor(textDim);
        c.accent = QColor(accent); c.accent2 = QColor(accent2);
        c.gridMajor = dark ? c.border.lighter(140) : c.border.darker(130);
        c.gridMinor = dark ? c.border : c.border.lighter(108);
        c.stepOff = c.raised;
        c.stepOffAlt = dark ? c.raised.lighter(125) : c.raised.darker(112);
        c.meterLow = QColor("#40c057"); c.meterMid = QColor("#fcc419"); c.meterHigh = QColor("#fa5252");
        return c;
    };
    // Thème maison, basé sur la couleur de l'appli Halfstar (#15151d)
    t.push_back(mk("Halfstar", true, "#0f0f15", "#15151d", "#1b1b25", "#24242f", "#2c2c39", "#ececf1", "#8a8a9c", "#f9b32f", "#e54fb4"));
    t.push_back(mk("Néon", true, "#08080c", "#101017", "#16161f", "#1f1f2b", "#2a2a3a", "#e9f1ff", "#7f89a3", "#22d3ee", "#e879f9"));
    t.push_back(mk("Graphite", true, "#1a1b1e", "#222327", "#282a2e", "#303237", "#3a3c42", "#e7e8ea", "#90939a", "#4ade80", "#f97316"));
    t.push_back(mk("Ardoise", true, "#151b24", "#1b2330", "#212b3a", "#2a3546", "#344156", "#e6edf6", "#8796ad", "#fbbf24", "#f472b6"));
    t.push_back(mk("Clair", false, "#e9eaee", "#f6f7f9", "#eceef2", "#ffffff", "#cfd3db", "#1d2129", "#69707d", "#6d4aff", "#e8590c"));
    return t;
}

Theme& Theme::instance() {
    static Theme th;
    static bool init = false;
    if (!init) { init = true; th.m_colors = buildThemes().front(); }
    return th;
}

QStringList Theme::names() const {
    QStringList l;
    for (auto& t : buildThemes()) l << t.name;
    return l;
}

void Theme::apply(const QString& name) {
    for (auto& t : buildThemes())
        if (t.name == name) m_colors = t;
    QSettings().setValue("ui/theme", m_colors.name);

    QPalette p;
    const auto& c = m_colors;
    p.setColor(QPalette::Window, c.window);
    p.setColor(QPalette::WindowText, c.text);
    p.setColor(QPalette::Base, c.panel);
    p.setColor(QPalette::AlternateBase, c.panelAlt);
    p.setColor(QPalette::Text, c.text);
    p.setColor(QPalette::Button, c.raised);
    p.setColor(QPalette::ButtonText, c.text);
    p.setColor(QPalette::Highlight, c.accent);
    p.setColor(QPalette::HighlightedText, c.dark ? QColor("#101010") : QColor("#ffffff"));
    p.setColor(QPalette::ToolTipBase, c.raised);
    p.setColor(QPalette::ToolTipText, c.text);
    p.setColor(QPalette::PlaceholderText, c.textDim);
    p.setColor(QPalette::Disabled, QPalette::Text, c.textDim);
    p.setColor(QPalette::Disabled, QPalette::ButtonText, c.textDim);
    p.setColor(QPalette::Disabled, QPalette::WindowText, c.textDim);
    QApplication::setPalette(p);
    qApp->setStyleSheet(styleSheet());
    emit changed();
}

QString Theme::styleSheet() const {
    const auto& c = m_colors;
    QString s = QStringLiteral(R"(
* { font-size: 10pt; }
QMainWindow, QDialog { background: %window%; }
QToolTip { background: %raised%; color: %text%; border: 1px solid %border%; padding: 4px; }
QMenuBar { background: %window%; color: %text%; padding: 2px; }
QMenuBar::item { padding: 4px 10px; border-radius: 4px; }
QMenuBar::item:selected { background: %raised%; }
QMenu { background: %panel%; color: %text%; border: 1px solid %border%; padding: 4px; }
QMenu::item { padding: 5px 24px 5px 14px; border-radius: 4px; }
QMenu::item:selected { background: %accent%; color: %onAccent%; }
QMenu::separator { height: 1px; background: %border%; margin: 4px 6px; }
QPushButton, QToolButton {
    background: %raised%; color: %text%; border: 1px solid %border%; border-radius: 5px; padding: 4px 10px;
}
QPushButton:hover, QToolButton:hover { border-color: %accent%; }
QPushButton:pressed, QToolButton:pressed { background: %panelAlt%; }
QPushButton:checked, QToolButton:checked { background: %accent%; color: %onAccent%; border-color: %accent%; }
QPushButton:disabled, QToolButton:disabled { color: %textDim%; }
QToolButton::menu-indicator { image: none; }
QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox {
    background: %raised%; color: %text%; border: 1px solid %border%; border-radius: 5px; padding: 3px 6px;
    selection-background-color: %accent%; selection-color: %onAccent%;
}
QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus { border-color: %accent%; }
QComboBox::drop-down { border: none; width: 18px; }
QComboBox QAbstractItemView { background: %panel%; color: %text%; border: 1px solid %border%; selection-background-color: %accent%; selection-color: %onAccent%; }
QSpinBox::up-button, QSpinBox::down-button, QDoubleSpinBox::up-button, QDoubleSpinBox::down-button { width: 0; border: none; }
QCheckBox { color: %text%; spacing: 6px; }
QCheckBox::indicator { width: 14px; height: 14px; border-radius: 3px; border: 1px solid %border%; background: %raised%; }
QCheckBox::indicator:checked { background: %accent%; border-color: %accent%; }
QTreeView, QListView, QListWidget, QTableView {
    background: %panel%; color: %text%; border: none; outline: none;
    selection-background-color: %raised%; selection-color: %text%;
}
QTreeView::item, QListWidget::item { padding: 3px 2px; border-radius: 4px; }
QTreeView::item:hover, QListWidget::item:hover { background: %panelAlt%; }
QTreeView::item:selected, QListWidget::item:selected { background: %raised%; color: %accent%; }
QHeaderView::section { background: %panel%; color: %textDim%; border: none; padding: 4px; }
QScrollBar:vertical { background: transparent; width: 10px; margin: 0; }
QScrollBar:horizontal { background: transparent; height: 10px; margin: 0; }
QScrollBar::handle { background: %border%; border-radius: 4px; min-height: 24px; min-width: 24px; }
QScrollBar::handle:hover { background: %textDim%; }
QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }
QSlider::groove:horizontal { height: 4px; background: %border%; border-radius: 2px; }
QSlider::handle:horizontal { width: 12px; margin: -5px 0; background: %accent%; border-radius: 6px; }
QProgressBar { background: %raised%; border: 1px solid %border%; border-radius: 5px; text-align: center; color: %text%; }
QProgressBar::chunk { background: %accent%; border-radius: 4px; }
QGroupBox { color: %textDim%; border: 1px solid %border%; border-radius: 6px; margin-top: 12px; padding-top: 6px; }
QGroupBox::title { subcontrol-origin: margin; left: 8px; padding: 0 4px; }
QLabel { color: %text%; }
QLabel[dim="true"] { color: %textDim%; }
QLabel[title="true"] { font-size: 12pt; font-weight: 600; }
QTabBar::tab { background: %panel%; color: %textDim%; padding: 6px 14px; border: none; }
QTabBar::tab:selected { color: %text%; border-bottom: 2px solid %accent%; }
QStatusBar { background: %window%; color: %textDim%; }
QSplitter::handle { background: %border%; }

/* Panneaux ancrés (Qt Advanced Docking System) */
ads--CDockContainerWidget { background: %window%; }
ads--CDockAreaWidget { background: %panel%; border: 1px solid %border%; border-radius: 6px; }
ads--CDockAreaTitleBar { background: %window%; border-bottom: 1px solid %border%; min-height: 30px; }
ads--CDockWidgetTab { background: %window%; border: none; padding: 0 12px; min-height: 30px; }
ads--CDockWidgetTab[activeTab="true"] { background: %panel%; border-bottom: 2px solid %accent%; }
ads--CDockWidgetTab QLabel { color: %textDim%; font-weight: 600; }
ads--CDockWidgetTab[activeTab="true"] QLabel { color: %text%; }
ads--CDockWidget { background: %panel%; }
ads--CDockSplitter::handle { background: %window%; }
ads--CTitleBarButton { background: transparent; border: none; padding: 2px; }
)");
    const QColor onAccent = c.dark ? QColor("#121212") : QColor("#ffffff");
    s.replace("%window%", c.window.name());
    s.replace("%panelAlt%", c.panelAlt.name());
    s.replace("%panel%", c.panel.name());
    s.replace("%raised%", c.raised.name());
    s.replace("%border%", c.border.name());
    s.replace("%textDim%", c.textDim.name());
    s.replace("%text%", c.text.name());
    s.replace("%onAccent%", onAccent.name());
    s.replace("%accent%", c.accent.name());
    return s;
}

} // namespace halfstar
