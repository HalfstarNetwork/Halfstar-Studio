#include "Theme.h"

#include <QApplication>
#include <QFontDatabase>
#include <QPalette>
#include <QSettings>
#include <QStyleHints>
#include <QWidget>

#ifdef _WIN32
#include <dwmapi.h>
#endif

namespace halfstar {

// ---------------------------------------------------------------------------
// Palettes — built on the Halfstar brand: cream (#f8f5f0), ink (#111),
// and the star gradient yellow #ffb72b → pink #ff5f8f → violet #9a6bff.
// ---------------------------------------------------------------------------
static ThemeColors darkPalette() {
    ThemeColors c;
    c.name = QStringLiteral("Dark");
    c.dark = true;
    c.window = QColor("#131216");
    c.panel = QColor("#1b1a1f");
    c.panelAlt = QColor("#201f25");
    c.raised = QColor("#29282f");
    c.hover = QColor("#33323a");
    c.field = QColor("#0f0e12");
    c.border = QColor("#2c2b32");
    c.text = QColor("#f3efe8");
    c.textDim = QColor("#99949f");
    c.accent = QColor("#ff5f8f");
    c.accent2 = QColor("#9a6bff");
    c.accentWarm = QColor("#ffb72b");
    c.gridMajor = QColor("#36353d");
    c.gridMinor = QColor("#242329");
    c.stepOff = QColor("#25242a");
    c.stepOffAlt = QColor("#2e2d34");
    c.meterLow = QColor("#5fd0a0");
    c.meterMid = QColor("#ffb72b");
    c.meterHigh = QColor("#ff5f6d");
    return c;
}

static ThemeColors lightPalette() {
    ThemeColors c;
    c.name = QStringLiteral("Light");
    c.dark = false;
    c.window = QColor("#e9e4dc");
    c.panel = QColor("#f8f5f0");
    c.panelAlt = QColor("#f1ece5");
    c.raised = QColor("#ffffff");
    c.hover = QColor("#efe9e1");
    c.field = QColor("#fffdfa");
    c.border = QColor("#ddd6cb");
    c.text = QColor("#17161a");
    c.textDim = QColor("#77717b");
    c.accent = QColor("#ec3f7c");
    c.accent2 = QColor("#7a4dff");
    c.accentWarm = QColor("#f0a10f");
    c.gridMajor = QColor("#d3ccc1");
    c.gridMinor = QColor("#e8e2d9");
    c.stepOff = QColor("#e7e1d8");
    c.stepOffAlt = QColor("#ddd6cb");
    c.meterLow = QColor("#2fa77a");
    c.meterMid = QColor("#e09a0c");
    c.meterHigh = QColor("#e5484d");
    return c;
}

Theme& Theme::instance() {
    static Theme th;
    static bool init = false;
    if (!init) { init = true; th.m_colors = darkPalette(); }
    return th;
}

void Theme::loadFonts() {
    // Halfstar Studio uses the operating system's own fonts (Segoe UI on Windows,
    // San Francisco on macOS, the desktop font on Linux).
    m_fontsLoaded = true;
}

QFont Theme::uiFont(qreal pt, int weight) {
    QFont f = QFontDatabase::systemFont(QFontDatabase::GeneralFont);
#ifdef Q_OS_WIN
    // Segoe UI Variable (Windows 11) when present, Segoe UI otherwise
    if (QFontDatabase::families().contains(QStringLiteral("Segoe UI Variable Text")))
        f.setFamily(QStringLiteral("Segoe UI Variable Text"));
    else
        f.setFamily(QStringLiteral("Segoe UI"));
#endif
    f.setPointSizeF(pt);
    f.setWeight(QFont::Weight(weight));
    return f;
}

QFont Theme::monoFont(qreal pt, int weight) {
    // Tabular figures for counters: the system monospace font
    QFont f = QFontDatabase::systemFont(QFontDatabase::FixedFont);
#ifdef Q_OS_WIN
    if (QFontDatabase::families().contains(QStringLiteral("Cascadia Mono"))) f.setFamily(QStringLiteral("Cascadia Mono"));
    else f.setFamily(QStringLiteral("Consolas"));
#endif
    f.setStyleHint(QFont::Monospace);
    f.setPointSizeF(pt);
    f.setWeight(QFont::Weight(weight));
    return f;
}

QFont Theme::displayFont(qreal pt, int weight) {
    return uiFont(pt, weight);
}

QLinearGradient Theme::brandGradient(qreal x0, qreal x1) {
    QLinearGradient g(x0, 0, x1, 0);
    g.setColorAt(0.0, QColor("#ffb72b"));
    g.setColorAt(0.5, QColor("#ff5f8f"));
    g.setColorAt(1.0, QColor("#9a6bff"));
    return g;
}

void Theme::styleWindow(QWidget* w) {
#ifdef _WIN32
    if (!w) return;
    const auto& c = Theme::c();
    HWND hwnd = reinterpret_cast<HWND>(w->winId());
    BOOL dark = c.dark ? TRUE : FALSE;
    DwmSetWindowAttribute(hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark));
    // Windows 11: title bar painted in the window color for a unified look
    COLORREF caption = RGB(c.window.red(), c.window.green(), c.window.blue());
    DwmSetWindowAttribute(hwnd, 35 /* DWMWA_CAPTION_COLOR */, &caption, sizeof(caption));
    COLORREF text = RGB(c.text.red(), c.text.green(), c.text.blue());
    DwmSetWindowAttribute(hwnd, 36 /* DWMWA_TEXT_COLOR */, &text, sizeof(text));
#else
    (void)w;
#endif
}

void Theme::apply(const QString& mode) {
    loadFonts();
    m_mode = modes().contains(mode) ? mode : QStringLiteral("Dark");
    bool dark = m_mode != QStringLiteral("Light");
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    if (m_mode == QStringLiteral("System"))
        dark = QGuiApplication::styleHints()->colorScheme() != Qt::ColorScheme::Light;
#endif
    m_colors = dark ? darkPalette() : lightPalette();
    QSettings().setValue("ui/theme", m_mode);

    QApplication::setFont(uiFont(9.5));
    QPalette p;
    const auto& c = m_colors;
    p.setColor(QPalette::Window, c.window);
    p.setColor(QPalette::WindowText, c.text);
    p.setColor(QPalette::Base, c.field);
    p.setColor(QPalette::AlternateBase, c.panelAlt);
    p.setColor(QPalette::Text, c.text);
    p.setColor(QPalette::Button, c.raised);
    p.setColor(QPalette::ButtonText, c.text);
    p.setColor(QPalette::Highlight, c.accent);
    p.setColor(QPalette::HighlightedText, QColor("#ffffff"));
    p.setColor(QPalette::ToolTipBase, c.raised);
    p.setColor(QPalette::ToolTipText, c.text);
    p.setColor(QPalette::PlaceholderText, c.textDim);
    p.setColor(QPalette::Link, c.accent);
    for (auto role : { QPalette::Text, QPalette::ButtonText, QPalette::WindowText })
        p.setColor(QPalette::Disabled, role, c.textDim);
    QApplication::setPalette(p);
    qApp->setStyleSheet(styleSheet());
    for (QWidget* w : QApplication::topLevelWidgets())
        if (w->isWindow() && w->isVisible()) styleWindow(w);
    emit changed();
}

QString Theme::styleSheet() const {
    const auto& c = m_colors;
    QString s = QStringLiteral(R"(
QMainWindow, QDialog { background: %window%; }
QWidget { color: %text%; }
QToolTip { background: %raised%; color: %text%; border: 1px solid %border%; border-radius: 6px; padding: 6px 8px; }

/* ---- Menus ---- */
QMenuBar { background: %window%; color: %textDim%; padding: 2px 6px; }
QMenuBar::item { padding: 5px 10px; border-radius: 6px; background: transparent; }
QMenuBar::item:selected { background: %raised%; color: %text%; }
QMenu { background: %raised%; color: %text%; border: 1px solid %border%; border-radius: 10px; padding: 6px; }
QMenu::item { padding: 6px 28px 6px 12px; border-radius: 6px; }
QMenu::item:selected { background: %accent%; color: #ffffff; }
QMenu::item:disabled { color: %textDim%; }
QMenu::separator { height: 1px; background: %border%; margin: 5px 8px; }
QMenu::indicator { width: 14px; height: 14px; margin-left: 6px; }

/* ---- Buttons ---- */
QPushButton, QToolButton {
    background: %raised%; color: %text%; border: 1px solid %border%; border-radius: 7px;
    padding: 5px 12px; min-height: 18px;
}
QPushButton:hover, QToolButton:hover { background: %hover%; }
QPushButton:pressed, QToolButton:pressed { background: %panelAlt%; }
QPushButton:checked, QToolButton:checked { background: %accentSoft%; color: %accent%; border-color: %accentLine%; }
QPushButton:disabled, QToolButton:disabled { color: %textDim%; background: %panelAlt%; }
QPushButton:default { border-color: %accentLine%; }
QPushButton[primary="true"] {
    color: #ffffff; border: none; font-weight: 600;
    background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #ffb72b, stop:0.5 #ff5f8f, stop:1 #9a6bff);
}
QPushButton[primary="true"]:hover { background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #ffc24d, stop:0.5 #ff76a0, stop:1 #ab84ff); }
QToolButton { padding: 4px 8px; }
QToolButton[flat="true"], QPushButton[flat="true"] { background: transparent; border-color: transparent; padding: 2px; }
QToolButton[flat="true"]:hover, QPushButton[flat="true"]:hover { background: %raised%; }
QToolButton[flat="true"]:checked { background: %accentSoft%; border-color: transparent; }
QToolButton::menu-indicator { image: none; width: 0; }
QPushButton { qproperty-iconSize: 14px 14px; }

/* Segmented control: a row of QToolButtons inside a [segmented] frame */
QFrame[segmented="true"] { background: %field%; border: 1px solid %border%; border-radius: 8px; }
QFrame[segmented="true"] QToolButton { background: transparent; border: none; border-radius: 6px; padding: 4px 12px; color: %textDim%; }
QFrame[segmented="true"] QToolButton:hover { color: %text%; }
QFrame[segmented="true"] QToolButton:checked { background: %raised%; color: %text%; }

/* ---- Fields ---- */
QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox, QPlainTextEdit, QTextEdit {
    background: %field%; color: %text%; border: 1px solid %border%; border-radius: 7px; padding: 4px 8px; min-height: 18px;
    selection-background-color: %accent%; selection-color: #ffffff;
}
QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus, QPlainTextEdit:focus { border-color: %accentLine%; }
QLineEdit[search="true"] { border-radius: 14px; padding-left: 12px; }
QComboBox::drop-down { border: none; width: 18px; }
QComboBox::down-arrow { image: url(%chevron%); width: 10px; height: 6px; margin-right: 8px; }
QComboBox QAbstractItemView { background: %raised%; color: %text%; border: 1px solid %border%; border-radius: 8px; outline: none; padding: 4px; selection-background-color: %accent%; selection-color: #ffffff; }
QSpinBox::up-button, QSpinBox::down-button, QDoubleSpinBox::up-button, QDoubleSpinBox::down-button { width: 0; border: none; }

QCheckBox, QRadioButton { color: %text%; spacing: 8px; }
QCheckBox::indicator { width: 16px; height: 16px; border-radius: 5px; border: 1px solid %borderStrong%; background: %field%; }
QCheckBox::indicator:checked { background: %accent%; border-color: %accent%; image: url(:/icons/check.png); }
QRadioButton::indicator { width: 16px; height: 16px; border-radius: 8px; border: 1px solid %borderStrong%; background: %field%; }
QRadioButton::indicator:checked { background: %accent%; border: 4px solid %field%; }

/* ---- Lists ---- */
QTreeView, QListView, QListWidget, QTableView { background: transparent; color: %text%; border: none; outline: none; }
QTreeView::item, QListWidget::item, QListView::item { padding: 5px 6px; border: none; border-radius: 6px; }
QTreeView::item:hover, QListWidget::item:hover, QListView::item:hover { background: %panelAlt%; }
QTreeView::item:selected, QListWidget::item:selected, QListView::item:selected { background: %accentSoft%; color: %text%; }
QTreeView::branch { background: transparent; }
QHeaderView::section { background: transparent; color: %textDim%; border: none; padding: 6px; font-weight: 600; }

/* ---- Scroll bars: thin, rounded, unobtrusive ---- */
QScrollBar:vertical { background: transparent; width: 10px; margin: 2px; }
QScrollBar:horizontal { background: transparent; height: 10px; margin: 2px; }
QScrollBar::handle { background: %borderStrong%; border-radius: 3px; min-height: 30px; min-width: 30px; margin: 1px; }
QScrollBar::handle:hover { background: %textDim%; }
QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }

QSlider::groove:horizontal { height: 4px; background: %field%; border-radius: 2px; }
QSlider::sub-page:horizontal { background: %accent%; border-radius: 2px; }
QSlider::handle:horizontal { width: 14px; height: 14px; margin: -6px 0; background: %text%; border-radius: 7px; }
QProgressBar { background: %field%; border: none; border-radius: 4px; text-align: center; color: %text%; height: 8px; }
QProgressBar::chunk { background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #ffb72b, stop:0.5 #ff5f8f, stop:1 #9a6bff); border-radius: 4px; }

/* ---- Typography helpers ---- */
QGroupBox { color: %textDim%; border: none; margin-top: 18px; padding-top: 6px; font-size: 8pt; font-weight: 700; }
QGroupBox::title { subcontrol-origin: margin; left: 0; padding: 0; }
QLabel { background: transparent; }
QLabel[dim="true"] { color: %textDim%; }
QLabel[title="true"] { font-size: 12pt; font-weight: 600; }
QLabel[section="true"] { color: %textDim%; font-size: 7.5pt; font-weight: 600; letter-spacing: 0.6px; }
QLabel[hint="true"] { color: %textDim%; font-size: 8.5pt; }

/* ---- Cards ---- */
QFrame[card="true"] { background: %raised%; border: 1px solid %border%; border-radius: 12px; }
QFrame[well="true"] { background: %field%; border: 1px solid %border%; border-radius: 10px; }

QTabWidget::pane { border: none; }
QTabBar { qproperty-drawBase: 0; }
QTabBar::tab { background: transparent; color: %textDim%; padding: 5px 12px; margin: 4px 2px; border-radius: 6px; }
QTabBar::tab:hover { color: %text%; }
QTabBar::tab:selected { color: %text%; background: %raised%; }
QStatusBar { background: %window%; color: %textDim%; }
QStatusBar::item { border: none; }
QSplitter::handle { background: transparent; }
QScrollArea { background: transparent; border: none; }
QScrollArea > QWidget > QWidget { background: transparent; }

/* ---- Docked panels: soft cards floating on the window background ---- */
ads--CDockContainerWidget { background: %window%; }
ads--CDockSplitter::handle { background: %window%; }
ads--CDockAreaWidget { background: %panel%; border: 1px solid %border%; border-radius: 12px; margin: 3px; }
ads--CDockAreaTitleBar { background: transparent; border: none; border-bottom: 1px solid %border%; min-height: 34px; max-height: 34px; padding: 0 6px; }
ads--CDockWidgetTab { background: transparent; border: none; padding: 0 12px; margin: 5px 2px; border-radius: 7px; min-height: 24px; }
ads--CDockWidgetTab:hover { background: %panelAlt%; }
ads--CDockWidgetTab[activeTab="true"] { background: %raised%; }
ads--CDockWidgetTab QLabel { color: %textDim%; font-weight: 600; font-size: 9pt; }
ads--CDockWidgetTab[activeTab="true"] QLabel { color: %text%; }
ads--CDockWidget { background: transparent; border: none; }
ads--CTitleBarButton { background: transparent; border: none; padding: 2px; }
)");
    auto rgba = [](QColor col, int a) {
        return QStringLiteral("rgba(%1,%2,%3,%4)").arg(col.red()).arg(col.green()).arg(col.blue()).arg(a);
    };
    s.replace("%accentSoft%", rgba(c.accent, c.dark ? 40 : 34));
    s.replace("%accentLine%", rgba(c.accent, 150));
    s.replace("%borderStrong%", (c.dark ? c.border.lighter(140) : c.border.darker(112)).name());
    s.replace("%chevron%", c.dark ? QStringLiteral(":/icons/chevron-light.png") : QStringLiteral(":/icons/chevron-dark.png"));
    s.replace("%window%", c.window.name());
    s.replace("%panelAlt%", c.panelAlt.name());
    s.replace("%panel%", c.panel.name());
    s.replace("%raised%", c.raised.name());
    s.replace("%hover%", c.hover.name());
    s.replace("%field%", c.field.name());
    s.replace("%border%", c.border.name());
    s.replace("%textDim%", c.textDim.name());
    s.replace("%text%", c.text.name());
    s.replace("%accent%", c.accent.name());
    return s;
}

} // namespace halfstar
