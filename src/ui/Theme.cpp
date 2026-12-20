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
// Palettes — neutral, flat surfaces in the spirit of macOS and JetBrains IDEs.
// The Halfstar pink is the only accent (selection, focus, playhead).
// ---------------------------------------------------------------------------
static ThemeColors darkPalette() {
    ThemeColors c;
    c.name = QStringLiteral("Dark");
    c.dark = true;
    c.window = QColor("#26272b");      // behind panels, title bar
    c.panel = QColor("#2e3034");       // panel surfaces
    c.panelAlt = QColor("#2a2c30");    // alternate rows
    c.raised = QColor("#3a3c41");      // buttons
    c.hover = QColor("#44464c");
    c.field = QColor("#232428");       // inputs, wells, editors
    c.border = QColor("#3e4046");
    c.text = QColor("#e3e4e8");
    c.textDim = QColor("#9a9da6");
    c.accent = QColor("#f2588a");
    c.accent2 = QColor("#9a7cff");
    c.accentWarm = QColor("#f0b23e");
    c.gridMajor = QColor("#4a4d54");
    c.gridMinor = QColor("#35373c");
    c.stepOff = QColor("#3a3c42");
    c.stepOffAlt = QColor("#44474d");
    c.meterLow = QColor("#58c08f");
    c.meterMid = QColor("#e8b33e");
    c.meterHigh = QColor("#ef5a5a");
    return c;
}

static ThemeColors lightPalette() {
    ThemeColors c;
    c.name = QStringLiteral("Light");
    c.dark = false;
    c.window = QColor("#e9eaee");
    c.panel = QColor("#f7f8fa");
    c.panelAlt = QColor("#f0f1f4");
    c.raised = QColor("#ffffff");
    c.hover = QColor("#eceef2");
    c.field = QColor("#ffffff");
    c.border = QColor("#d3d5db");
    c.text = QColor("#1f2023");
    c.textDim = QColor("#6c707e");
    c.accent = QColor("#dc2f6c");
    c.accent2 = QColor("#6f4ef0");
    c.accentWarm = QColor("#d48a06");
    c.gridMajor = QColor("#c6c9d0");
    c.gridMinor = QColor("#e1e3e8");
    c.stepOff = QColor("#e2e4e9");
    c.stepOffAlt = QColor("#d4d7dd");
    c.meterLow = QColor("#2e9e6b");
    c.meterMid = QColor("#d48a06");
    c.meterHigh = QColor("#d93b3b");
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

bool Theme::systemIsDark() {
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    const auto scheme = QGuiApplication::styleHints()->colorScheme();
    if (scheme != Qt::ColorScheme::Unknown) return scheme == Qt::ColorScheme::Dark;
#endif
#ifdef _WIN32
    QSettings reg(QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize"),
                  QSettings::NativeFormat);
    return reg.value(QStringLiteral("AppsUseLightTheme"), 1).toInt() == 0;
#else
    return QGuiApplication::palette().color(QPalette::Window).lightness() < 128;
#endif
}

void Theme::apply(const QString& mode) {
    loadFonts();
    m_mode = modes().contains(mode) ? mode : QStringLiteral("System");
    const bool dark = m_mode == QStringLiteral("System") ? systemIsDark() : m_mode == QStringLiteral("Dark");
    m_colors = dark ? darkPalette() : lightPalette();
    QSettings().setValue("ui/appearance", m_mode);
    static bool watching = false;
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    if (!watching) {
        watching = true;
        QObject::connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, this, [this] {
            if (m_mode == QStringLiteral("System")) apply(m_mode);
        });
    }
#else
    (void)watching;
#endif

    QApplication::setFont(uiFont(9.5));
    QPalette p;
    const auto& c = m_colors;
    p.setColor(QPalette::Window, c.panel);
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
    p.setColor(QPalette::Mid, c.border);
    p.setColor(QPalette::Dark, c.border);
    for (auto role : { QPalette::Text, QPalette::ButtonText, QPalette::WindowText })
        p.setColor(QPalette::Disabled, role, c.textDim);
    QApplication::setPalette(p);
    qApp->setStyleSheet(styleSheet());
    // Live switch: re-polish and repaint everything (custom-painted widgets read Theme::c())
    for (QWidget* w : QApplication::allWidgets()) {
        w->setPalette(p);
        w->update();
    }
    for (QWidget* w : QApplication::topLevelWidgets())
        if (w->isWindow() && w->isVisible()) styleWindow(w);
    emit changed();
}

QString Theme::styleSheet() const {
    const auto& c = m_colors;
    QString s = QStringLiteral(R"(
QMainWindow, QDialog { background: %panel%; }
QWidget { color: %text%; }
QToolTip { background: %raised%; color: %text%; border: 1px solid %border%; border-radius: 4px; padding: 4px 6px; }

/* ---- Menus ---- */
QMenuBar { background: transparent; color: %text%; padding: 0; spacing: 0; }
QMenuBar::item { padding: 4px 9px; border-radius: 5px; background: transparent; }
QMenuBar::item:selected { background: %hover%; }
QMenu { background: %raised%; color: %text%; border: 1px solid %border%; border-radius: 8px; padding: 4px; }
QMenu::item { padding: 5px 28px 5px 10px; border-radius: 4px; }
QMenu::item:selected { background: %accent%; color: #ffffff; }
QMenu::item:disabled { color: %textDim%; }
QMenu::separator { height: 1px; background: %border%; margin: 4px 6px; }
QMenu::indicator { width: 14px; height: 14px; margin-left: 4px; }

/* ---- Buttons: flat, one border, no gradients ---- */
QPushButton, QToolButton {
    background: %raised%; color: %text%; border: 1px solid %border%; border-radius: 6px;
    padding: 3px 10px; min-height: 20px;
}
QPushButton:hover, QToolButton:hover { background: %hover%; }
QPushButton:pressed, QToolButton:pressed { background: %panelAlt%; }
QPushButton:checked, QToolButton:checked { background: %accentSoft%; color: %text%; border-color: %accentLine%; }
QPushButton:disabled, QToolButton:disabled { color: %textDim%; }
QPushButton:default { border-color: %accentLine%; }
QPushButton[primary="true"] { background: %accent%; color: #ffffff; border-color: %accent%; font-weight: 600; }
QPushButton[primary="true"]:hover { background: %accentHover%; }
QToolButton { padding: 3px 6px; }
QToolButton[flat="true"], QPushButton[flat="true"] { background: transparent; border-color: transparent; }
QToolButton[flat="true"]:hover, QPushButton[flat="true"]:hover { background: %hover%; }
QToolButton[flat="true"]:checked, QPushButton[flat="true"]:checked { background: %accentSoft%; border-color: transparent; }
QToolButton::menu-indicator { image: none; width: 0; }
QPushButton[pill="true"] { border-radius: 11px; padding: 2px 12px; background: transparent; border-color: transparent; color: %textDim%; }
QPushButton[pill="true"]:hover { background: %hover%; color: %text%; }
QPushButton[pill="true"]:checked { background: %raised%; border-color: %border%; color: %text%; }

/* Segmented control: a row of QToolButtons inside a [segmented] frame */
QFrame[segmented="true"] { background: %field%; border: 1px solid %border%; border-radius: 6px; }
QFrame[segmented="true"] QToolButton { background: transparent; border: none; border-radius: 4px; padding: 2px 10px; color: %textDim%; }
QFrame[segmented="true"] QToolButton:hover { color: %text%; }
QFrame[segmented="true"] QToolButton:checked { background: %raised%; color: %text%; }

/* ---- Fields ---- */
QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox, QPlainTextEdit, QTextEdit {
    background: %field%; color: %text%; border: 1px solid %border%; border-radius: 6px; padding: 2px 8px; min-height: 20px;
    selection-background-color: %accent%; selection-color: #ffffff;
}
QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus, QPlainTextEdit:focus, QTextEdit:focus { border-color: %accentLine%; }
QLineEdit[search="true"] { border-radius: 6px; }
QComboBox { padding-right: 22px; }
QComboBox::drop-down { border: none; width: 20px; }
QComboBox::down-arrow { image: url(%chevron%); width: 10px; height: 6px; margin-right: 6px; }
QComboBox QAbstractItemView { background: %raised%; color: %text%; border: 1px solid %border%; border-radius: 6px; outline: none; padding: 2px; selection-background-color: %accent%; selection-color: #ffffff; }
QSpinBox::up-button, QSpinBox::down-button, QDoubleSpinBox::up-button, QDoubleSpinBox::down-button { width: 0; border: none; }

QCheckBox, QRadioButton { color: %text%; spacing: 6px; background: transparent; }
QCheckBox::indicator { width: 14px; height: 14px; border-radius: 4px; border: 1px solid %borderStrong%; background: %field%; }
QCheckBox::indicator:checked { background: %accent%; border-color: %accent%; image: url(:/icons/check.png); }
QRadioButton::indicator { width: 14px; height: 14px; border-radius: 7px; border: 1px solid %borderStrong%; background: %field%; }
QRadioButton::indicator:checked { background: %accent%; border: 4px solid %field%; }

/* ---- Lists ---- */
QTreeView, QListView, QListWidget, QTableView { background: transparent; color: %text%; border: none; outline: none; }
QTreeView::item, QListWidget::item, QListView::item { padding: 3px 4px; border: none; border-radius: 4px; }
QTreeView::item:hover, QListWidget::item:hover, QListView::item:hover { background: %hover%; }
QTreeView::item:selected, QListWidget::item:selected, QListView::item:selected { background: %accentSoft%; color: %text%; }
QTreeView::branch { background: transparent; }
QHeaderView::section { background: transparent; color: %textDim%; border: none; padding: 4px; font-weight: 600; }

/* ---- Scroll bars ---- */
QScrollBar:vertical { background: transparent; width: 10px; margin: 1px; }
QScrollBar:horizontal { background: transparent; height: 10px; margin: 1px; }
QScrollBar::handle { background: %borderStrong%; border-radius: 4px; min-height: 28px; min-width: 28px; margin: 1px; }
QScrollBar::handle:hover { background: %textDim%; }
QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }

QSlider::groove:horizontal { height: 4px; background: %field%; border: 1px solid %border%; border-radius: 2px; }
QSlider::sub-page:horizontal { background: %accent%; border-radius: 2px; }
QSlider::handle:horizontal { width: 12px; height: 12px; margin: -5px 0; background: %raised%; border: 1px solid %borderStrong%; border-radius: 6px; }
QProgressBar { background: %field%; border: 1px solid %border%; border-radius: 4px; text-align: center; color: %text%; height: 8px; }
QProgressBar::chunk { background: %accent%; border-radius: 3px; }

/* ---- Typography helpers ---- */
QGroupBox { color: %textDim%; border: none; margin-top: 16px; padding-top: 4px; font-size: 8pt; font-weight: 600; }
QGroupBox::title { subcontrol-origin: margin; left: 0; padding: 0; }
QLabel { background: transparent; }
QLabel[dim="true"] { color: %textDim%; }
QLabel[title="true"] { font-size: 11pt; font-weight: 600; }
QLabel[section="true"] { color: %textDim%; font-size: 8pt; font-weight: 600; }
QLabel[hint="true"] { color: %textDim%; font-size: 8.5pt; }

/* ---- Cards ---- */
QFrame[card="true"] { background: %raised%; border: 1px solid %border%; border-radius: 8px; }
QFrame[well="true"] { background: %field%; border: 1px solid %border%; border-radius: 6px; }
QFrame[toolbar="true"] { background: %panel%; border: none; border-bottom: 1px solid %border%; }
QFrame[hline="true"] { background: %border%; max-height: 1px; min-height: 1px; border: none; }

QTabWidget::pane { border: none; }
QTabBar { qproperty-drawBase: 0; }
QTabBar::tab { background: transparent; color: %textDim%; padding: 4px 10px; margin: 2px 1px; border-radius: 5px; }
QTabBar::tab:hover { color: %text%; background: %hover%; }
QTabBar::tab:selected { color: %text%; background: %raised%; }
QStatusBar { background: %window%; color: %textDim%; border-top: 1px solid %border%; }
QStatusBar::item { border: none; }
QStatusBar QLabel { color: %textDim%; }
QSplitter::handle { background: %border%; }
QSplitter::handle:horizontal { width: 1px; }
QSplitter::handle:vertical { height: 1px; }
QScrollArea { background: transparent; border: none; }
QScrollArea > QWidget > QWidget { background: transparent; }

/* ---- Home ---- */
QPushButton[templateCard="true"] { background: %raised%; border: 1px solid %border%; border-radius: 8px; text-align: left; padding: 0; }
QPushButton[templateCard="true"]:hover { border-color: %accentLine%; background: %raised%; }

/* ---- Mixer ---- */
QFrame#strip { background: %panel%; border: 1px solid %border%; border-radius: 6px; }
QFrame#strip[selected="true"] { background: %raised%; border-color: %accentLine%; }
QSlider::groove:vertical { width: 4px; background: %field%; border: 1px solid %border%; border-radius: 2px; }
QSlider::handle:vertical { height: 10px; width: 22px; margin: 0 -10px; background: %raised%; border: 1px solid %borderStrong%; border-radius: 3px; }
QSlider::add-page:vertical { background: %accentSoft%; border-radius: 2px; }

/* ---- Custom title bar ---- */
QWidget#titleBar { background: %window%; border-bottom: 1px solid %border%; }
QWidget#titleBar QToolButton[caption="true"] { background: transparent; border: none; border-radius: 0; min-width: 44px; min-height: 36px; padding: 0; }
QWidget#titleBar QToolButton[caption="true"]:hover { background: %hover%; }
QWidget#titleBar QToolButton#closeButton:hover { background: #e81123; }
QLabel#projectTitle { color: %textDim%; }
QFrame#transport { background: %field%; border: 1px solid %border%; border-radius: 6px; }

/* ---- Docked tabs (one window, closable tabs) ---- */
ads--CDockManager { background: %window%; }
ads--CDockContainerWidget { background: %window%; }
ads--CDockSplitter::handle { background: %window%; }
ads--CDockAreaWidget { background: %panel%; border: 1px solid %border%; border-radius: 0; margin: 0; }
ads--CDockAreaTitleBar { background: %window%; border: none; border-bottom: 1px solid %border%; min-height: 30px; max-height: 30px; padding: 0; }
ads--CDockWidgetTab { background: transparent; border: none; border-right: 1px solid %border%; padding: 0 6px 0 12px; margin: 0; min-height: 30px; }
ads--CDockWidgetTab:hover { background: %hover%; }
ads--CDockWidgetTab[activeTab="true"] { background: %panel%; border-bottom: 2px solid %accent%; }
ads--CDockWidgetTab QLabel { color: %textDim%; font-size: 9pt; }
ads--CDockWidgetTab[activeTab="true"] QLabel { color: %text%; }
ads--CDockWidget { background: %panel%; border: none; }
ads--CDockWidget > QScrollArea { background: %panel%; }
ads--CTitleBarButton { background: transparent; border: none; padding: 2px; border-radius: 4px; }
ads--CTitleBarButton:hover { background: %hover%; }
#tabCloseButton { background: transparent; border: none; border-radius: 4px; padding: 2px; qproperty-iconSize: 10px; }
#tabCloseButton:hover { background: %hover%; }
)");
    auto rgba = [](QColor col, int a) {
        return QStringLiteral("rgba(%1,%2,%3,%4)").arg(col.red()).arg(col.green()).arg(col.blue()).arg(a);
    };
    s.replace("%accentSoft%", rgba(c.accent, c.dark ? 46 : 36));
    s.replace("%accentHover%", (c.dark ? c.accent.lighter(112) : c.accent.darker(110)).name());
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
