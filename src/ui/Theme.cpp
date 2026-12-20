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
        c.gridMajor = dark ? c.border.lighter(125) : c.border.darker(115);
        c.gridMinor = dark ? c.panelAlt.lighter(118) : c.border.lighter(106);
        c.stepOff = dark ? c.panel.lighter(135) : c.raised.darker(106);
        c.stepOffAlt = dark ? c.panel.lighter(155) : c.raised.darker(114);
        c.meterLow = QColor(dark ? "#3fb27f" : "#2f9e6f"); c.meterMid = QColor("#d9b23f"); c.meterHigh = QColor("#e5484d");
        return c;
    };
    // Palette sobre : gris neutres mats, un seul accent réservé à la sélection et à la lecture
    t.push_back(mk("Halfstar", true, "#121316", "#18191d", "#1d1e23", "#24262b", "#2c2e34", "#d8d9de", "#7d808a", "#fc5ea1", "#b06bff"));
    t.push_back(mk("Minuit", true, "#0f1218", "#151922", "#1a1f29", "#222833", "#2a313d", "#d6dce6", "#7a8496", "#8b7cff", "#e8679a"));
    t.push_back(mk("Graphite", true, "#161616", "#1c1c1c", "#212121", "#2a2a2a", "#333333", "#dadada", "#858585", "#e0e0e0", "#fc5ea1"));
    t.push_back(mk("Clair", false, "#e4e5e9", "#f3f4f6", "#ebecef", "#ffffff", "#d2d4da", "#1e2026", "#6b6f7a", "#d6337f", "#7c4dff"));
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
* { font-size: 9pt; }
QMainWindow, QDialog { background: %window%; }
QToolTip { background: %raised%; color: %text%; border: 1px solid %border%; padding: 5px 7px; }
QMenuBar { background: %window%; color: %textDim%; padding: 1px 4px; border-bottom: 1px solid %border%; }
QMenuBar::item { padding: 4px 9px; border-radius: 3px; background: transparent; }
QMenuBar::item:selected { background: %raised%; color: %text%; }
QMenu { background: %panel%; color: %text%; border: 1px solid %border%; padding: 4px; }
QMenu::item { padding: 5px 28px 5px 12px; border-radius: 3px; }
QMenu::item:selected { background: %raised%; }
QMenu::separator { height: 1px; background: %border%; margin: 4px 4px; }
QMenu::indicator { width: 12px; height: 12px; }
QToolBar { background: %window%; border: none; border-bottom: 1px solid %border%; spacing: 4px; padding: 0; }

QPushButton { qproperty-iconSize: 13px 13px; }
QPushButton, QToolButton {
    background: %raised%; color: %text%; border: 1px solid %border%; border-radius: 4px; padding: 3px 9px; min-height: 18px;
}
QPushButton:hover, QToolButton:hover { background: %hover%; }
QPushButton:pressed, QToolButton:pressed { background: %panelAlt%; }
QPushButton:checked, QToolButton:checked { background: %accentSoft%; color: %accent%; border-color: %accentLine%; }
QPushButton:disabled, QToolButton:disabled { color: %textDim%; }
QToolButton[flat="true"] { background: transparent; border-color: transparent; padding: 3px; }
QToolButton[flat="true"]:hover { background: %raised%; }
QToolButton[flat="true"]:checked { background: %accentSoft%; border-color: transparent; }
QToolButton::menu-indicator { image: none; width: 0; }

QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox {
    background: %field%; color: %text%; border: 1px solid %border%; border-radius: 4px; padding: 2px 6px; min-height: 18px;
    selection-background-color: %accentSoft%; selection-color: %text%;
}
QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus { border-color: %accentLine%; }
QComboBox::drop-down { border: none; width: 16px; }
QComboBox::down-arrow { image: url(%chevron%); width: 10px; height: 6px; margin-right: 6px; }
QComboBox QAbstractItemView { background: %panel%; color: %text%; border: 1px solid %border%; outline: none; padding: 2px; selection-background-color: %raised%; selection-color: %text%; }
QSpinBox::up-button, QSpinBox::down-button, QDoubleSpinBox::up-button, QDoubleSpinBox::down-button { width: 0; border: none; }

QCheckBox { color: %text%; spacing: 6px; }
QCheckBox::indicator { width: 13px; height: 13px; border-radius: 3px; border: 1px solid %borderStrong%; background: %field%; }
QCheckBox::indicator:checked { background: %accent%; border-color: %accent%; }

QTreeView, QListView, QListWidget, QTableView {
    background: transparent; color: %text%; border: none; outline: none; show-decoration-selected: 1;
}
QTreeView::item, QListWidget::item { padding: 3px 4px; border: none; }
QTreeView::item:hover, QListWidget::item:hover { background: %panelAlt%; }
QTreeView::item:selected, QListWidget::item:selected { background: %raised%; color: %text%; }
QTreeView::branch { background: transparent; }
QHeaderView::section { background: %panel%; color: %textDim%; border: none; padding: 4px; }

QScrollBar:vertical { background: transparent; width: 9px; margin: 2px; }
QScrollBar:horizontal { background: transparent; height: 9px; margin: 2px; }
QScrollBar::handle { background: %borderStrong%; border-radius: 3px; min-height: 28px; min-width: 28px; }
QScrollBar::handle:hover { background: %textDim%; }
QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }

QSlider::groove:horizontal { height: 3px; background: %borderStrong%; border-radius: 1px; }
QSlider::handle:horizontal { width: 10px; margin: -4px 0; background: %text%; border-radius: 5px; }
QProgressBar { background: %field%; border: 1px solid %border%; border-radius: 4px; text-align: center; color: %text%; height: 14px; }
QProgressBar::chunk { background: %accent%; border-radius: 3px; }

QGroupBox { color: %textDim%; border: none; border-top: 1px solid %border%; margin-top: 16px; padding-top: 8px; font-weight: 600; }
QGroupBox::title { subcontrol-origin: margin; left: 0; padding: 0 6px 0 0; text-transform: uppercase; }
QLabel { color: %text%; background: transparent; }
QLabel[dim="true"] { color: %textDim%; }
QLabel[title="true"] { font-size: 10pt; font-weight: 600; }
QLabel[section="true"] { color: %textDim%; font-size: 8pt; font-weight: 600; letter-spacing: 1px; }

QTabWidget::pane { border: none; border-top: 1px solid %border%; }
QTabBar { qproperty-drawBase: 0; }
QTabBar::tab { background: transparent; color: %textDim%; padding: 6px 12px; border: none; border-bottom: 2px solid transparent; }
QTabBar::tab:hover { color: %text%; }
QTabBar::tab:selected { color: %text%; border-bottom: 2px solid %accent%; }
QStatusBar { background: %window%; color: %textDim%; border-top: 1px solid %border%; }
QStatusBar::item { border: none; }
QSplitter::handle { background: %window%; width: 4px; height: 4px; }
QScrollArea { background: transparent; border: none; }
QScrollArea > QWidget > QWidget { background: transparent; }

/* Panneaux ancrés */
ads--CDockContainerWidget { background: %window%; }
ads--CDockSplitter::handle { background: %window%; }
ads--CDockAreaWidget { background: %panel%; border: 1px solid %border%; border-radius: 0; }
ads--CDockAreaTitleBar { background: %window%; border: none; border-bottom: 1px solid %border%; min-height: 28px; max-height: 28px; }
ads--CDockWidgetTab { background: transparent; border: none; border-right: 1px solid %border%; padding: 0 14px; min-height: 28px; }
ads--CDockWidgetTab[activeTab="true"] { background: %panel%; }
ads--CDockWidgetTab QLabel { color: %textDim%; font-weight: 600; font-size: 8.5pt; }
ads--CDockWidgetTab[activeTab="true"] QLabel { color: %text%; }
ads--CDockWidgetTab[focused="true"] { border-top: 2px solid %accent%; }
ads--CDockWidget { background: %panel%; border: none; }
ads--CTitleBarButton { background: transparent; border: none; padding: 2px; }
)");
    const QColor onAccent = c.dark ? QColor("#121212") : QColor("#ffffff");
    auto rgba = [](QColor col, int a) { return QStringLiteral("rgba(%1,%2,%3,%4)").arg(col.red()).arg(col.green()).arg(col.blue()).arg(a); };
    s.replace("%accentSoft%", rgba(c.accent, c.dark ? 38 : 30));
    s.replace("%accentLine%", rgba(c.accent, 150));
    s.replace("%hover%", (c.dark ? c.raised.lighter(118) : c.raised.darker(104)).name());
    s.replace("%field%", (c.dark ? c.window.lighter(115) : QColor("#ffffff")).name());
    s.replace("%borderStrong%", (c.dark ? c.border.lighter(135) : c.border.darker(112)).name());
    s.replace("%chevron%", c.dark ? QStringLiteral(":/icons/chevron-clair.png") : QStringLiteral(":/icons/chevron-sombre.png"));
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
