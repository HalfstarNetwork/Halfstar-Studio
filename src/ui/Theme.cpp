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
QToolTip { background: %raised%; color: %text%; border: 1px solid %borderStrong%; border-radius: 3px; padding: 3px 6px; }

/* ---- Menus: compact, like a desktop application ---- */
QMenuBar { background: transparent; color: %text%; padding: 0; spacing: 0; }
QMenuBar::item { padding: 3px 8px; border-radius: 4px; background: transparent; }
QMenuBar::item:selected { background: %hover%; }
QMenu { background: %raised%; color: %text%; border: 1px solid %borderStrong%; border-radius: 6px; padding: 4px 0; }
QMenu::item { padding: 4px 24px 4px 12px; margin: 0 4px; border-radius: 3px; }
QMenu::item:selected { background: %accent%; color: #ffffff; }
QMenu::item:disabled { color: %textDim%; }
QMenu::separator { height: 1px; background: %border%; margin: 4px 0; }
QMenu::indicator { width: 13px; height: 13px; margin-left: 6px; }

/* ---- Tool buttons are borderless icons (toolbars), push buttons are dialog buttons ---- */
QToolButton { background: transparent; color: %text%; border: 1px solid transparent; border-radius: 4px; padding: 2px 5px; min-height: 20px; }
QToolButton:hover { background: %hover%; }
QToolButton:pressed { background: %pressed%; }
QToolButton:checked { background: %accentSoft%; color: %accentText%; }
QToolButton:disabled { color: %textDim%; }
QToolButton::menu-indicator { image: none; width: 0; }
QToolButton[framed="true"] { background: %raised%; border-color: %border%; }
QToolButton[framed="true"]:hover { background: %hover%; }

QPushButton { background: %raised%; color: %text%; border: 1px solid %borderStrong%; border-radius: 4px; padding: 3px 12px; min-height: 18px; }
QPushButton:hover { background: %hover%; }
QPushButton:pressed { background: %pressed%; }
QPushButton:checked { background: %accentSoft%; border-color: %accentLine%; }
QPushButton:disabled { color: %textDim%; }
QPushButton:default, QPushButton[primary="true"] { background: %accent%; color: #ffffff; border-color: %accent%; }
QPushButton:default:hover, QPushButton[primary="true"]:hover { background: %accentHover%; }
QPushButton[flat="true"], QToolButton[flat="true"] { background: transparent; border-color: transparent; }
QPushButton[flat="true"]:hover, QToolButton[flat="true"]:hover { background: %hover%; }
QPushButton[pill="true"] { border-radius: 4px; padding: 2px 10px; background: transparent; border-color: transparent; color: %textDim%; }
QPushButton[pill="true"]:hover { background: %hover%; color: %text%; }
QPushButton[pill="true"]:checked { background: %hover%; color: %text%; border-color: transparent; }

/* Segmented control */
QFrame[segmented="true"] { background: %field%; border: 1px solid %border%; border-radius: 4px; }
QFrame[segmented="true"] QToolButton { border: none; border-radius: 3px; padding: 1px 9px; color: %textDim%; }
QFrame[segmented="true"] QToolButton:hover { color: %text%; background: transparent; }
QFrame[segmented="true"] QToolButton:checked { background: %raised%; color: %text%; }

/* ---- Fields ---- */
QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox, QPlainTextEdit, QTextEdit {
    background: %field%; color: %text%; border: 1px solid %borderStrong%; border-radius: 4px; padding: 1px 6px; min-height: 20px;
    selection-background-color: %accent%; selection-color: #ffffff;
}
QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus, QPlainTextEdit:focus, QTextEdit:focus { border: 1px solid %accent%; }
QComboBox { padding-right: 20px; }
QComboBox:hover { border-color: %textDim%; }
QComboBox::drop-down { border: none; width: 18px; }
QComboBox::down-arrow { image: url(%chevron%); width: 9px; height: 5px; margin-right: 6px; }
QComboBox QAbstractItemView { background: %raised%; color: %text%; border: 1px solid %borderStrong%; outline: none; padding: 2px; selection-background-color: %accent%; selection-color: #ffffff; }
QSpinBox::up-button, QSpinBox::down-button, QDoubleSpinBox::up-button, QDoubleSpinBox::down-button { width: 0; border: none; }

QCheckBox, QRadioButton { color: %text%; spacing: 6px; background: transparent; }
QCheckBox::indicator { width: 13px; height: 13px; border-radius: 3px; border: 1px solid %borderStrong%; background: %field%; }
QCheckBox::indicator:checked { background: %accent%; border-color: %accent%; image: url(:/icons/check.png); }
QRadioButton::indicator { width: 13px; height: 13px; border-radius: 7px; border: 1px solid %borderStrong%; background: %field%; }
QRadioButton::indicator:checked { background: %accent%; border: 4px solid %field%; }

/* ---- Lists and trees: full-width rows, square selection ---- */
QTreeView, QListView, QListWidget, QTableView { background: %panel%; alternate-background-color: %panelAlt%; color: %text%; border: none; outline: none; show-decoration-selected: 1; }
QTreeView::item, QListWidget::item, QListView::item { padding: 2px 2px; border: none; min-height: 20px; }
QTreeView::item:hover, QListWidget::item:hover, QListView::item:hover { background: %hover%; }
QTreeView::item:selected, QListWidget::item:selected, QListView::item:selected { background: %selection%; color: %text%; }
QTreeView::item:selected:active, QListWidget::item:selected:active, QListView::item:selected:active { background: %selectionActive%; }
QTreeView::branch { background: transparent; }
QTreeView::branch:has-children:closed { image: url(%branchClosed%); }
QTreeView::branch:has-children:open { image: url(%branchOpen%); }
QHeaderView::section { background: %panel%; color: %textDim%; border: none; border-bottom: 1px solid %border%; padding: 3px 6px; }

/* ---- Scroll bars: thin overlay style ---- */
QScrollBar:vertical { background: transparent; width: 9px; margin: 0; }
QScrollBar:horizontal { background: transparent; height: 9px; margin: 0; }
QScrollBar::handle { background: %scroll%; border-radius: 3px; min-height: 24px; min-width: 24px; margin: 2px; }
QScrollBar::handle:hover { background: %textDim%; }
QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }

QSlider::groove:horizontal { height: 3px; background: %borderStrong%; border-radius: 1px; }
QSlider::sub-page:horizontal { background: %accent%; border-radius: 1px; }
QSlider::handle:horizontal { width: 12px; height: 12px; margin: -5px 0; background: %knobCap%; border: 1px solid %borderStrong%; border-radius: 6px; }
QProgressBar { background: %field%; border: 1px solid %border%; border-radius: 3px; text-align: center; color: %text%; height: 6px; }
QProgressBar::chunk { background: %accent%; border-radius: 2px; }

/* ---- Typography helpers ---- */
QGroupBox { color: %textDim%; border: none; margin-top: 14px; padding-top: 2px; font-weight: 600; }
QGroupBox::title { subcontrol-origin: margin; left: 0; padding: 0; }
QLabel { background: transparent; }
QLabel[dim="true"] { color: %textDim%; }
QLabel[title="true"] { font-weight: 600; }
QLabel[section="true"] { color: %textDim%; font-weight: 600; }
QLabel[hint="true"] { color: %textDim%; }

/* ---- Surfaces: separated by hairlines, not boxed ---- */
QFrame[card="true"] { background: %panel%; border: none; border-bottom: 1px solid %border%; border-radius: 0; }
QFrame[well="true"] { background: %field%; border: 1px solid %border%; border-radius: 4px; }
QFrame[toolbar="true"] { background: %panel%; border: none; border-bottom: 1px solid %border%; }
QFrame[hline="true"] { background: %border%; max-height: 1px; min-height: 1px; border: none; }
QFrame[vline="true"] { background: %border%; max-width: 1px; min-width: 1px; border: none; }
QFrame[header="true"] { background: %panel%; border: none; border-bottom: 1px solid %border%; }

QTabWidget::pane { border: none; border-top: 1px solid %border%; }
QTabBar { qproperty-drawBase: 0; }
QTabBar::tab { background: transparent; color: %textDim%; padding: 5px 10px; margin: 0; border: none; border-bottom: 2px solid transparent; }
QTabBar::tab:hover { color: %text%; }
QTabBar::tab:selected { color: %text%; border-bottom: 2px solid %accent%; }
QStatusBar { background: %window%; color: %textDim%; border-top: 1px solid %border%; min-height: 22px; }
QStatusBar::item { border: none; }
QStatusBar QLabel { color: %textDim%; padding: 0 4px; }
QSplitter::handle { background: %border%; }
QSplitter::handle:horizontal { width: 1px; }
QSplitter::handle:vertical { height: 1px; }
QScrollArea { background: transparent; border: none; }
QScrollArea > QWidget > QWidget { background: transparent; }

/* ---- Device modules (instrument and effect panels) ---- */
QFrame[module="true"] { background: %module%; border: 1px solid %border%; border-radius: 5px; }
QLabel[moduleTitle="true"] { color: %textDim%; font-size: 7.5pt; font-weight: 600; letter-spacing: 0.5px; }

/* ---- Home (welcome screen) ---- */
QFrame#homeSidebar { background: %window%; border-right: 1px solid %border%; }
QListWidget#homeNav { background: transparent; }
QListWidget#homeNav::item { padding: 5px 6px; border-radius: 4px; }
QListWidget#homeNav::item:selected { background: %selection%; }
QListWidget#projectList, QFrame#templatePicker { background: %panel%; border: 1px solid %border%; border-radius: 5px; }
QListWidget#templateCategories, QListWidget#templateList { background: transparent; border: none; }
QListWidget#templateCategories::item { padding-left: 10px; }
QListWidget#projectList::item, QListWidget#templateList::item { padding: 0; }
QPushButton[templateCard="true"] { background: %raised%; border: 1px solid %border%; border-radius: 6px; text-align: left; padding: 0; }
QPushButton[templateCard="true"]:hover { border-color: %accent%; background: %raised%; }

/* ---- Mixer ---- */
QWidget#mixerStrips { background: %console%; }
QLabel[readout="true"] { background: %field%; border: 1px solid %border%; border-radius: 3px; margin: 0 6px; padding: 1px 0; }
QToolButton[mute="true"], QToolButton[solo="true"] { background: %raised%; border: 1px solid %border%; border-radius: 3px; padding: 0; font-weight: 600; color: %textDim%; }
QToolButton[mute="true"]:hover, QToolButton[solo="true"]:hover { color: %text%; }
QToolButton[mute="true"]:checked { background: #e5a72b; border-color: #e5a72b; color: #1d1d1f; }
QToolButton[solo="true"]:checked { background: #3b8de0; border-color: #3b8de0; color: #ffffff; }

/* ---- Custom title bar ---- */
QWidget#titleBar { background: %window%; border-bottom: 1px solid %border%; }
QWidget#titleBar QToolButton[caption="true"] { background: transparent; border: none; border-radius: 0; min-width: 46px; min-height: 38px; padding: 0; }
QWidget#titleBar QToolButton[caption="true"]:hover { background: %hover%; }
QWidget#titleBar QToolButton#closeButton:hover { background: #c42b1c; }
QLabel#projectTitle { color: %textDim%; }
QFrame#transport { background: transparent; border: none; }
QLabel#timeDisplay { background: %field%; border: 1px solid %border%; border-radius: 4px; padding: 1px 8px; color: %text%; }

/* ---- Docked tabs (one window, closable tabs) ---- */
ads--CDockManager { background: %window%; }
ads--CDockContainerWidget { background: %window%; }
ads--CDockSplitter::handle { background: %border%; }
ads--CDockAreaWidget { background: %panel%; border: none; margin: 0; }
ads--CDockAreaTitleBar { background: %window%; border: none; border-bottom: 1px solid %border%; min-height: 32px; max-height: 32px; padding: 0; }
ads--CDockWidgetTab { background: transparent; border: none; padding: 0 4px 0 12px; margin: 0; min-height: 32px; }
ads--CDockWidgetTab:hover { background: %hover%; }
ads--CDockWidgetTab[activeTab="true"] { background: %panel%; border-bottom: 2px solid %accent%; }
ads--CDockWidgetTab QLabel { color: %textDim%; }
ads--CDockWidgetTab[activeTab="true"] QLabel { color: %text%; }
ads--CDockWidget { background: %panel%; border: none; }
ads--CDockWidget > QScrollArea { background: %panel%; }
ads--CTitleBarButton { background: transparent; border: none; padding: 3px; border-radius: 4px; }
ads--CTitleBarButton:hover { background: %hover%; }
#tabCloseButton { background: transparent; border: none; border-radius: 3px; padding: 2px; qproperty-iconSize: 9px; }
#tabCloseButton:hover { background: %pressed%; }
)");
    auto rgba = [](QColor col, int a) {
        return QStringLiteral("rgba(%1,%2,%3,%4)").arg(col.red()).arg(col.green()).arg(col.blue()).arg(a);
    };
    s.replace("%accentSoft%", rgba(c.accent, c.dark ? 40 : 28));
    s.replace("%accentText%", (c.dark ? c.accent.lighter(125) : c.accent.darker(115)).name());
    s.replace("%selectionActive%", c.dark ? QStringLiteral("#2e436e") : QStringLiteral("#d4e2ff"));
    s.replace("%selection%", c.dark ? QStringLiteral("#393b40") : QStringLiteral("#dfe1e5"));
    s.replace("%module%", c.dark ? QStringLiteral("#292a2e") : QStringLiteral("#ffffff"));
    s.replace("%console%", c.dark ? QStringLiteral("#1f2023") : QStringLiteral("#dcdee3"));
    s.replace("%pressed%", (c.dark ? c.hover.lighter(115) : c.hover.darker(106)).name());
    s.replace("%scroll%", rgba(c.text, c.dark ? 60 : 70));
    s.replace("%knobCap%", c.dark ? QStringLiteral("#d6d7db") : QStringLiteral("#ffffff"));
    s.replace("%branchClosed%", c.dark ? QStringLiteral(":/icons/branch-closed-light.png") : QStringLiteral(":/icons/branch-closed-dark.png"));
    s.replace("%branchOpen%", c.dark ? QStringLiteral(":/icons/chevron-light.png") : QStringLiteral(":/icons/chevron-dark.png"));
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
