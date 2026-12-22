#include "Theme.h"

#include <QMutex>
#include <QApplication>
#include <QFontDatabase>
#include <QPalette>
#include <QSettings>
#include <QStyleHints>
#include <QWidget>
#include <QMenu>
#include <cmath>
#include <algorithm>

#ifdef _WIN32
#include <dwmapi.h>
#endif
#include <optional>

namespace halfstar {

// ---------------------------------------------------------------------------
// Palettes — neutral, flat surfaces in the spirit of macOS and JetBrains IDEs.
// One accent colour (macOS blue by default) for selection, focus and the playhead.
// ---------------------------------------------------------------------------
static ThemeColors darkPalette() {
    ThemeColors c;
    c.name = QStringLiteral("Dark");
    c.dark = true;
    c.window = QColor("#26272b");      // behind panels, title bar
    c.panel = QColor("#2e3034");       // panel surfaces
    c.panelAlt = QColor("#2a2c30");    // alternate rows
    c.raised = QColor("#3a3c41");
    c.hover = QColor("#3f4146");
    c.field = QColor("#232428");       // inputs, wells, editors
    c.border = QColor("#3e4046");
    c.text = QColor("#e6e7eb");
    c.textDim = QColor("#9a9da6");
    c.accent2 = QColor("#9a7cff");
    c.accentWarm = QColor("#f0b23e");
    c.gridMajor = QColor("#4a4d54");
    c.gridMinor = QColor("#35373c");
    c.stepOff = QColor("#3a3c42");
    c.stepOffAlt = QColor("#44474d");
    c.meterLow = QColor("#30d158");
    c.meterMid = QColor("#ffd60a");
    c.meterHigh = QColor("#ff453a");
    c.control = QColor("#46484e");
    c.controlHover = QColor("#52545a");
    c.menu = QColor("#36383d");
    return c;
}

static ThemeColors lightPalette() {
    ThemeColors c;
    c.name = QStringLiteral("Light");
    c.dark = false;
    c.window = QColor("#e8e9ed");
    c.panel = QColor("#f6f7f9");
    c.panelAlt = QColor("#eff0f3");
    c.raised = QColor("#ffffff");
    c.hover = QColor("#e7e8ec");
    c.field = QColor("#ffffff");
    c.border = QColor("#d7d9de");
    c.text = QColor("#1d1d1f");
    c.textDim = QColor("#6e6e73");
    c.accent2 = QColor("#6f4ef0");
    c.accentWarm = QColor("#d48a06");
    c.gridMajor = QColor("#c6c9d0");
    c.gridMinor = QColor("#e1e3e8");
    c.stepOff = QColor("#e2e4e9");
    c.stepOffAlt = QColor("#d4d7dd");
    c.meterLow = QColor("#28cd41");
    c.meterMid = QColor("#ffcc00");
    c.meterHigh = QColor("#ff3b30");
    c.control = QColor("#e3e4e8");
    c.controlHover = QColor("#d8d9de");
    c.menu = QColor("#ffffff");
    return c;
}

static QColor mix(const QColor& a, const QColor& b, qreal t) {
    return QColor::fromRgbF(a.redF() * t + b.redF() * (1 - t), a.greenF() * t + b.greenF() * (1 - t), a.blueF() * t + b.blueF() * (1 - t));
}

QStringList Theme::accents() {
    return { QStringLiteral("Blue"), QStringLiteral("Purple"), QStringLiteral("Pink"), QStringLiteral("Red"), QStringLiteral("Orange"),
             QStringLiteral("Green"), QStringLiteral("Graphite"), QStringLiteral("Halfstar") };
}

QColor Theme::accentColor(const QString& name, bool dark) {
    // macOS system accent colours (dark / light variants)
    if (name == QStringLiteral("Purple")) return dark ? QColor("#bf5af2") : QColor("#9a3fd0");
    if (name == QStringLiteral("Pink")) return dark ? QColor("#ff375f") : QColor("#e8264f");
    if (name == QStringLiteral("Red")) return dark ? QColor("#ff453a") : QColor("#e0362b");
    if (name == QStringLiteral("Orange")) return dark ? QColor("#ff9f0a") : QColor("#e57f00");
    if (name == QStringLiteral("Green")) return dark ? QColor("#30d158") : QColor("#1fa83a");
    if (name == QStringLiteral("Graphite")) return dark ? QColor("#98989d") : QColor("#7c7c82");
    if (name == QStringLiteral("Halfstar")) return dark ? QColor("#f2588a") : QColor("#dc2f6c");
    return dark ? QColor("#0a84ff") : QColor("#007aff");
}

// Floating popups (menus, pop-up lists, tooltips): the style sheet draws them with round corners,
// so their window is transparent. Windows only allows it without a frame and without its own
// shadow, which is square; its rounding is turned off, as it is not the same as ours.
class PopupStyler : public QObject {
public:
    using QObject::QObject;
    static bool isPopup(QWidget* w) {
        return qobject_cast<QMenu*>(w) || w->inherits("QComboBoxPrivateContainer") || w->inherits("QTipLabel");
    }
    bool eventFilter(QObject* o, QEvent* e) override {
        if (!o->isWidgetType()) return false;
        auto* w = static_cast<QWidget*>(o);
        if (e->type() == QEvent::Polish && isPopup(w) && w->isWindow() && !w->isVisible()) {
            constexpr Qt::WindowFlags bare = Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint;
            if ((w->windowFlags() & bare) != bare) w->setWindowFlags(w->windowFlags() | bare);
            w->setAttribute(Qt::WA_TranslucentBackground);
        }
#ifdef _WIN32
        if (e->type() == QEvent::Show && isPopup(w)) {
            const DWORD square = 1; // DWMWCP_DONOTROUND
            DwmSetWindowAttribute(reinterpret_cast<HWND>(w->winId()), 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &square, sizeof(square));
        }
#endif
        return false;
    }
};

Theme& Theme::instance() {
    static Theme th;
    static bool init = false;
    if (!init) { init = true; th.m_colors = darkPalette(); }
    return th;
}

void Theme::loadFonts() {
    if (m_fontsLoaded) return;
    // Inter (SIL Open Font License) — a clean, macOS-like interface font
    for (const char* w : { "Regular", "Medium", "SemiBold", "Bold" })
        QFontDatabase::addApplicationFont(QStringLiteral(":/fonts/Inter-%1.ttf").arg(QLatin1String(w)));
    m_fontsLoaded = true;
}

// The fonts chosen in the settings. They are asked for at every text that is drawn, also by the thread
// that draws: reading the settings and the list of the fonts of the computer each time is slow
namespace {
struct Fonts { QFont ui, mono; qreal size = 9.5; };
QMutex g_fontsLock;
std::optional<Fonts> g_fonts;

Fonts readFonts() {
    Fonts f;
    const QSettings s;
    f.size = std::clamp(s.value("ui/fontSize", 9.5).toDouble(), 8.0, 13.0);
    const QStringList families = QFontDatabase::families();
    f.ui = QFontDatabase::systemFont(QFontDatabase::GeneralFont);
    // Tabular figures for counters: the system monospace font
    f.mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    if (s.value("ui/font", QStringLiteral("Inter")).toString() == QStringLiteral("Inter") && families.contains(QStringLiteral("Inter"))) {
        f.ui.setFamily(QStringLiteral("Inter"));
    } else {
#ifdef Q_OS_WIN
        f.ui.setFamily(families.contains(QStringLiteral("Segoe UI Variable Text")) ? QStringLiteral("Segoe UI Variable Text") : QStringLiteral("Segoe UI"));
#endif
    }
#ifdef Q_OS_WIN
    f.mono.setFamily(families.contains(QStringLiteral("Cascadia Mono")) ? QStringLiteral("Cascadia Mono") : QStringLiteral("Consolas"));
#endif
    f.mono.setStyleHint(QFont::Monospace);
    return f;
}
Fonts fonts() {
    const QMutexLocker lock(&g_fontsLock);
    if (!g_fonts) g_fonts = readFonts();
    return *g_fonts;
}
void forgetFonts() {
    const QMutexLocker lock(&g_fontsLock);
    g_fonts.reset();
}
} // namespace

qreal Theme::baseFontSize() { return fonts().size; }

QFont Theme::uiFont(qreal pt, int weight) {
    Fonts f = fonts();
    f.ui.setPointSizeF(pt * f.size / 9.5);
    f.ui.setWeight(QFont::Weight(weight));
    return f.ui;
}

QFont Theme::monoFont(qreal pt, int weight) {
    Fonts f = fonts();
    f.mono.setPointSizeF(pt * f.size / 9.5);
    f.mono.setWeight(QFont::Weight(weight));
    return f.mono;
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

void Theme::applyScaleSetting() {
    // Must run before QApplication is created; an explicit QT_SCALE_FACTOR wins
    if (qEnvironmentVariableIsSet("QT_SCALE_FACTOR")) return;
    const double scale = QSettings(QStringLiteral("Halfstar"), QStringLiteral("Halfstar Studio")).value("ui/scale", 1.0).toDouble();
    if (scale >= 0.5 && scale <= 3.0 && std::abs(scale - 1.0) > 0.01)
        qputenv("QT_SCALE_FACTOR", QByteArray::number(scale, 'f', 2));
}

void Theme::setAccent(const QString& name) {
    QSettings().setValue("ui/accent", accents().contains(name) ? name : QStringLiteral("Blue"));
    apply(m_mode);
}

void Theme::setLook(const Look& look) {
    m_look = look;
    apply(m_mode);
}

void Theme::setFont(const QString& family, qreal pointSize) {
    QSettings s;
    s.setValue("ui/font", family);
    s.setValue("ui/fontSize", pointSize);
    forgetFonts();
    apply(m_mode);
}

void Theme::styleWindow(QWidget* w) {
#ifdef _WIN32
    if (!w) return;
    const auto& c = Theme::c();
    HWND hwnd = reinterpret_cast<HWND>(w->winId());
    BOOL dark = c.dark ? TRUE : FALSE;
    DwmSetWindowAttribute(hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark));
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
    m_accent = QSettings().value("ui/accent", QStringLiteral("Blue")).toString();
    m_colors.accent = accentColor(m_accent, dark);
    // colour overrides of the current look
    for (auto it = m_look.colors.cbegin(); it != m_look.colors.cend(); ++it) {
        if (!it.value().isValid()) continue;
        static const QMap<QString, QColor ThemeColors::*> fields = {
            { "window", &ThemeColors::window }, { "panel", &ThemeColors::panel }, { "panelAlt", &ThemeColors::panelAlt },
            { "raised", &ThemeColors::raised }, { "hover", &ThemeColors::hover }, { "field", &ThemeColors::field },
            { "border", &ThemeColors::border }, { "text", &ThemeColors::text }, { "textDim", &ThemeColors::textDim },
            { "accent", &ThemeColors::accent }, { "control", &ThemeColors::control }, { "controlHover", &ThemeColors::controlHover },
            { "menu", &ThemeColors::menu }, { "gridMajor", &ThemeColors::gridMajor }, { "gridMinor", &ThemeColors::gridMinor },
            { "stepOff", &ThemeColors::stepOff }, { "stepOffAlt", &ThemeColors::stepOffAlt },
        };
        if (auto f = fields.value(it.key(), nullptr)) m_colors.*f = it.value();
    }
    m_colors.selection = mix(m_colors.accent, m_colors.panel, dark ? 0.38 : 0.22);
    QSettings().setValue("ui/appearance", m_mode);
    static bool watching = false;
    if (!watching) {
        watching = true;
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
        QObject::connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, this, [this] {
            if (m_mode == QStringLiteral("System")) apply(m_mode);
        });
#endif
        qApp->installEventFilter(new PopupStyler(qApp));
    }

    forgetFonts();
    QFont appFont = uiFont(9.5);
    appFont.setHintingPreference(QFont::PreferVerticalHinting);
    QApplication::setFont(appFont);
    QPalette p;
    const auto& c = m_colors;
    p.setColor(QPalette::Window, c.panel);
    p.setColor(QPalette::WindowText, c.text);
    p.setColor(QPalette::Base, c.field);
    p.setColor(QPalette::AlternateBase, c.panelAlt);
    p.setColor(QPalette::Text, c.text);
    p.setColor(QPalette::Button, c.control);
    p.setColor(QPalette::ButtonText, c.text);
    p.setColor(QPalette::Highlight, c.accent);
    p.setColor(QPalette::HighlightedText, QColor("#ffffff"));
    p.setColor(QPalette::ToolTipBase, c.menu);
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
QToolTip { background: %menu%; color: %text%; border: 1px solid %borderStrong%; border-radius: 6px; padding: 4px 8px; }

/* ---- Menus: floating, rounded, accent highlight (macOS) ---- */
QMenuBar { background: transparent; color: %text%; padding: 0; spacing: 2px; }
QMenuBar::item { padding: 6px 11px; border-radius: 6px; background: transparent; }
QMenuBar::item:selected { background: %hover%; }
QMenuBar::item:pressed { background: %controlHover%; }
QMenu { background: %menu%; color: %text%; border: 1px solid %menuBorder%; border-radius: 9px; padding: 5px 0; }
QMenu::item { padding: 5px 28px 5px 12px; margin: 0 5px; border-radius: 5px; background: transparent; }
QMenu::item:selected { background: %accent%; color: #ffffff; }
QMenu::item:disabled { color: %textDim%; }
QMenu::separator { height: 1px; background: %border%; margin: 5px 10px; }
QMenu::indicator { width: 14px; height: 14px; margin-left: 6px; }
QMenu::right-arrow { image: url(%branchClosed%); width: 8px; height: 10px; margin-right: 8px; }

/* ---- Toolbar buttons: borderless icons ---- */
QToolButton { background: transparent; color: %text%; border: none; border-radius: 6px; padding: 4px 7px; min-height: 20px; }
QToolButton:hover { background: %hover%; }
QToolButton:pressed { background: %controlHover%; }
QToolButton:checked { background: %accentSoft%; color: %accentText%; }
QToolButton:disabled { color: %textDim%; }
QToolButton::menu-indicator { image: none; width: 0; }
QToolButton[framed="true"] { background: %control%; padding: 4px 12px; }
QToolButton[framed="true"]:hover { background: %controlHover%; }

/* ---- Push buttons: filled, rounded (macOS) ---- */
QPushButton { background: %control%; color: %text%; border: none; border-radius: 6px; padding: 5px 16px; min-height: 18px; }
QPushButton:hover { background: %controlHover%; }
QPushButton:pressed { background: %controlPressed%; }
QPushButton:checked { background: %accentSoft%; color: %accentText%; }
QPushButton:disabled { color: %textDim%; }
QPushButton:default, QPushButton[primary="true"] { background: %accent%; color: #ffffff; }
QPushButton:default:hover, QPushButton[primary="true"]:hover { background: %accentHover%; }
QPushButton[flat="true"], QToolButton[flat="true"] { background: transparent; }
QPushButton[flat="true"]:hover, QToolButton[flat="true"]:hover { background: %hover%; }
QPushButton[pill="true"] { padding: 3px 12px; background: transparent; color: %textDim%; }
QPushButton[pill="true"]:hover { background: %hover%; color: %text%; }
QPushButton[pill="true"]:checked { background: %accent%; color: #ffffff; }

/* Segmented control: the selected segment takes the accent */
QFrame[segmented="true"] { background: %control%; border: none; border-radius: 7px; }
QFrame[segmented="true"] QToolButton { border: none; border-radius: 6px; padding: 4px 14px; color: %text%; }
QFrame[segmented="true"] QToolButton:hover { background: %controlHover%; }
QFrame[segmented="true"] QToolButton:checked { background: %accent%; color: #ffffff; }

/* ---- Fields ---- */
QLineEdit, QSpinBox, QDoubleSpinBox, QPlainTextEdit, QTextEdit {
    background: %field%; color: %text%; border: 1px solid %fieldBorder%; border-radius: 6px; padding: 3px 8px; min-height: 20px;
    selection-background-color: %accent%; selection-color: #ffffff;
}
QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QPlainTextEdit:focus, QTextEdit:focus { border: 1px solid %accent%; }
QSpinBox::up-button, QSpinBox::down-button, QDoubleSpinBox::up-button, QDoubleSpinBox::down-button { width: 0; border: none; }

/* ---- Pop-up buttons (all combo boxes): raised, rounded, accent chevrons ---- */
QComboBox {
    background: %popupBg%; color: %text%; border: 1px solid %fieldBorder%; border-bottom-color: %fieldBorderBottom%;
    border-radius: 6px; padding: 3px 30px 3px 10px; min-height: 20px;
    combobox-popup: 0;
}
QComboBox:hover { background: %popupHover%; }
QComboBox:on { border-color: %accent%; }
QComboBox:disabled { color: %textDim%; }
QComboBox::drop-down { subcontrol-origin: padding; subcontrol-position: center right; width: 18px; height: 18px; right: 4px;
    border: none; border-radius: 5px; background: %accent%; }
QComboBox::down-arrow { image: url(:/icons/updown-white.png); width: 8px; height: 11px; }
QComboBox QAbstractItemView { background: %menu%; color: %text%; border: none; outline: none; padding: 2px;
    selection-background-color: %accent%; selection-color: #ffffff; }
QComboBox QAbstractItemView::item { min-height: 26px; padding: 0 10px; border-radius: 5px; }
QComboBox QAbstractItemView::item:selected { background: %accent%; color: #ffffff; }
QComboBoxPrivateContainer { background: %menu%; border: 1px solid %menuBorder%; border-radius: 9px; padding: 4px; }

QCheckBox, QRadioButton { color: %text%; spacing: 8px; background: transparent; }
QCheckBox::indicator { width: 15px; height: 15px; border-radius: 4px; border: 1px solid %fieldBorder%; background: %popupBg%; }
QCheckBox::indicator:hover { border-color: %textDim%; }
QCheckBox::indicator:checked { background: %accent%; border-color: %accent%; image: url(:/icons/check.png); }
QRadioButton::indicator { width: 15px; height: 15px; border-radius: 8px; border: 1px solid %fieldBorder%; background: %popupBg%; }
QRadioButton::indicator:checked { background: #ffffff; border: 5px solid %accent%; }

/* ---- Lists and trees ---- */
QTreeView, QListView, QListWidget, QTableView { background: %panel%; alternate-background-color: %panelAlt%; color: %text%; border: none; outline: none; show-decoration-selected: 1; }
QTreeView::item, QListWidget::item, QListView::item { padding: 3px 2px; border: none; min-height: 22px; }
QTreeView::item:hover, QListWidget::item:hover, QListView::item:hover { background: %hover%; }
QTreeView::item:selected, QListWidget::item:selected, QListView::item:selected { background: %selection%; color: %text%; }
QTreeView::branch { background: transparent; }
QTreeView::branch:has-children:closed { image: url(%branchClosed%); }
QTreeView::branch:has-children:open { image: url(%branchOpen%); }
QHeaderView::section { background: %panel%; color: %textDim%; border: none; border-bottom: 1px solid %border%; padding: 4px 6px; }

/* ---- Scroll bars: thin overlay style ---- */
QScrollBar:vertical { background: transparent; width: 10px; margin: 0; }
QScrollBar:horizontal { background: transparent; height: 10px; margin: 0; }
QScrollBar::handle { background: %scroll%; border-radius: 4px; min-height: 28px; min-width: 28px; margin: 2px; }
QScrollBar::handle:hover { background: %textDim%; }
QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }

/* ---- Sliders and progress: accent track, white pill knob ---- */
QSlider { min-height: 22px; }
QSlider::groove:horizontal { height: 5px; background: %track%; border-radius: 2px; }
QSlider::sub-page:horizontal { background: %accent%; border-radius: 2px; }
QSlider::handle:horizontal { width: 24px; height: 16px; margin: -6px 0; background: #ffffff; border: 1px solid %knobBorder%; border-radius: 8px; }
QProgressBar { background: %track%; border: none; border-radius: 3px; max-height: 6px; text-align: center; color: transparent; }
QProgressBar::chunk { background: %accent%; border-radius: 3px; }

/* ---- Tabs inside panels: a centred segmented control ---- */
QTabWidget::pane { border: none; }
QTabWidget::tab-bar { alignment: center; }
QTabBar { qproperty-drawBase: 0; }
QTabBar::tab { background: %control%; color: %text%; padding: 4px 16px; margin: 8px 0 6px 0; border: none; min-width: 56px; }
QTabBar::tab:first { border-top-left-radius: 7px; border-bottom-left-radius: 7px; }
QTabBar::tab:last { border-top-right-radius: 7px; border-bottom-right-radius: 7px; }
QTabBar::tab:only-one { border-radius: 7px; }
QTabBar::tab:hover { background: %controlHover%; }
QTabBar::tab:selected { background: %accent%; color: #ffffff; }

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
QFrame[well="true"] { background: %field%; border: 1px solid %border%; border-radius: 6px; }
QFrame[toolbar="true"] { background: %panel%; border: none; border-bottom: 1px solid %border%; min-height: 34px; }
QFrame[hline="true"] { background: %border%; max-height: 1px; min-height: 1px; border: none; }
QFrame[vline="true"] { background: %border%; max-width: 1px; min-width: 1px; border: none; }
QFrame[header="true"] { background: %panel%; border: none; border-bottom: 1px solid %border%; }

QStatusBar { background: %window%; color: %textDim%; border-top: 1px solid %border%; min-height: 24px; }
QStatusBar::item { border: none; }
QStatusBar QLabel { color: %textDim%; padding: 0 4px; }
QSplitter::handle { background: %border%; }
QSplitter::handle:horizontal { width: 1px; }
QSplitter::handle:vertical { height: 1px; }
QScrollArea { background: transparent; border: none; }
QScrollArea > QWidget > QWidget { background: transparent; }

/* ---- Device modules (instrument and effect panels) ---- */
QFrame[module="true"] { background: %module%; border: 1px solid %border%; border-radius: 8px; }
QLabel[moduleTitle="true"] { color: %textDim%; font-weight: 600; }

/* ---- Home (welcome screen) ---- */
QFrame#homeSidebar { background: %window%; border-right: 1px solid %border%; }
QListWidget#homeNav { background: transparent; }
QListWidget#homeNav::item { padding: 5px 8px; border-radius: 6px; }
QListWidget#homeNav::item:selected { background: %selection%; }
QListWidget#projectList, QFrame#templatePicker { background: %panel%; border: 1px solid %border%; border-radius: 8px; }
QListWidget#templateCategories, QListWidget#templateList { background: transparent; border: none; }
QListWidget#templateCategories::item { padding-left: 10px; border-radius: 6px; margin: 0 4px; }
QListWidget#projectList::item, QListWidget#templateList::item { padding: 0; }

/* ---- Mixer ---- */
QWidget#mixerStrips { background: %console%; }
QLabel[readout="true"] { background: %field%; border: 1px solid %border%; border-radius: 4px; margin: 0 6px; padding: 1px 0; }
QToolButton[mute="true"], QToolButton[solo="true"] { background: %control%; border: none; border-radius: 4px; padding: 0; font-weight: 600; color: %textDim%; }
QToolButton[mute="true"]:hover, QToolButton[solo="true"]:hover { color: %text%; }
QToolButton[mute="true"]:checked { background: #ffb340; color: #1d1d1f; }
QToolButton[solo="true"]:checked { background: %accent%; color: #ffffff; }

/* ---- Title bar (IntelliJ-style: big, clearly visible controls) ---- */
QWidget#titleBar { background: %window%; border-bottom: 1px solid %border%; }
QWidget#titleBar QMenuBar { font-weight: 500; }
QWidget#titleBar QToolButton[caption="true"] { background: transparent; border: none; border-radius: 0; min-width: 46px; min-height: 44px; padding: 0; }
QWidget#titleBar QToolButton[caption="true"]:hover { background: %hover%; }
QWidget#titleBar QToolButton#closeButton:hover { background: #c42b1c; }
QToolButton#projectWidget { padding: 5px 10px; border-radius: 7px; font-weight: 600; }
QToolButton#projectWidget:hover { background: %hover%; }
QToolButton[transport="true"] { background: %control%; border-radius: 7px; padding: 0; min-width: 34px; min-height: 30px; }
QToolButton[transport="true"]:hover { background: %controlHover%; }
QToolButton[transport="true"]:checked { background: %accentSoft%; }
QToolButton#recordButton:checked { background: rgba(255,69,58,60); }
QToolButton[titleIcon="true"] { min-width: 32px; min-height: 30px; padding: 0; border-radius: 7px; }
QFrame#transport { background: transparent; border: none; }
QLabel#timeDisplay { background: %field%; border: 1px solid %fieldBorder%; border-radius: 7px; padding: 0 10px; color: %text%; min-height: 28px; }
QWidget#titleBar QDoubleSpinBox { border-radius: 7px; min-height: 22px; font-weight: 500; }

/* ---- Docked tabs (one window, closable tabs) ---- */
ads--CDockContainerWidget { background: %window%; }
ads--CDockSplitter::handle { background: %border%; }
ads--CDockAreaWidget { background: %panel%; border: none; margin: 0; }
ads--CDockAreaTitleBar { background: %window%; border: none; border-bottom: 1px solid %border%; min-height: 36px; max-height: 36px; padding: 0; }
ads--CDockWidgetTab { background: transparent; border: none; padding: 0 4px 0 14px; margin: 0; min-height: 36px; }
ads--CDockWidgetTab:hover { background: %hover%; }
ads--CDockWidgetTab[activeTab="true"] { background: %panel%; border-bottom: 2px solid %accent%; }
ads--CDockWidgetTab QLabel { color: %textDim%; }
ads--CDockWidgetTab[activeTab="true"] QLabel { color: %text%; font-weight: 500; }
ads--CDockWidget { background: %panel%; border: none; }
ads--CDockWidget > QScrollArea { background: %panel%; }
ads--CTitleBarButton { background: transparent; border: none; padding: 4px; border-radius: 6px; }
ads--CTitleBarButton:hover { background: %hover%; }
#tabCloseButton { background: transparent; border: none; border-radius: 4px; padding: 3px; qproperty-iconSize: 9px; }
#tabCloseButton:hover { background: %controlHover%; }
)");
    auto rgba = [](QColor col, int a) {
        return QStringLiteral("rgba(%1,%2,%3,%4)").arg(col.red()).arg(col.green()).arg(col.blue()).arg(a);
    };
    const bool d = c.dark;
    s.replace("%accentSoft%", rgba(c.accent, d ? 48 : 34));
    s.replace("%accentHover%", (d ? c.accent.lighter(112) : c.accent.darker(108)).name());
    s.replace("%accentLine%", rgba(c.accent, 150));
    s.replace("%accentText%", (d ? c.accent.lighter(125) : c.accent.darker(112)).name());
    s.replace("%selection%", c.selection.name());
    s.replace("%controlPressed%", (d ? c.controlHover.lighter(112) : c.controlHover.darker(106)).name());
    s.replace("%controlHover%", c.controlHover.name());
    s.replace("%control%", c.control.name());
    s.replace("%menuBorder%", d ? QStringLiteral("#4a4c52") : QStringLiteral("#d0d2d7"));
    s.replace("%menu%", c.menu.name());
    s.replace("%popupBg%", d ? QStringLiteral("#3d3f44") : QStringLiteral("#ffffff"));
    s.replace("%popupHover%", d ? QStringLiteral("#45474c") : QStringLiteral("#fafafb"));
    s.replace("%fieldBorderBottom%", d ? QStringLiteral("#2c2d31") : QStringLiteral("#c4c6cc"));
    s.replace("%fieldBorder%", d ? QStringLiteral("#4b4d53") : QStringLiteral("#d3d5da"));
    s.replace("%track%", d ? QStringLiteral("#4a4c52") : QStringLiteral("#dcdde1"));
    s.replace("%knobBorder%", d ? QStringLiteral("#2a2b2f") : QStringLiteral("#c8cacf"));
    s.replace("%borderStrong%", (d ? c.border.lighter(140) : c.border.darker(112)).name());
    s.replace("%chevron%", d ? QStringLiteral(":/icons/chevron-light.png") : QStringLiteral(":/icons/chevron-dark.png"));
    s.replace("%scroll%", rgba(c.text, d ? 60 : 70));
    s.replace("%branchClosed%", d ? QStringLiteral(":/icons/branch-closed-light.png") : QStringLiteral(":/icons/branch-closed-dark.png"));
    s.replace("%branchOpen%", d ? QStringLiteral(":/icons/chevron-light.png") : QStringLiteral(":/icons/chevron-dark.png"));
    s.replace("%module%", d ? QStringLiteral("#2a2b2f") : QStringLiteral("#ffffff"));
    s.replace("%console%", d ? QStringLiteral("#1f2023") : QStringLiteral("#dcdee3"));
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
    if (m_look.glass) {     // rounder menus
        s.replace(QStringLiteral("border-radius: 9px"), QStringLiteral("border-radius: 13px"));
        s.replace(QStringLiteral("margin: 0 5px; border-radius: 5px"), QStringLiteral("margin: 0 5px; border-radius: 8px"));
    }
    return s;
}

} // namespace halfstar
