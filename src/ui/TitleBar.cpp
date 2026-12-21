#include "TitleBar.h"
#include "Icons.h"
#include "Theme.h"
#include "core/App.h"
#include "widgets/Meter.h"

#include <QApplication>
#include <QDoubleSpinBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenuBar>
#include <QMouseEvent>
#include <QToolButton>
#include <QWindow>
#include <QMenu>
#include <QAbstractSpinBox>
#include <QAbstractButton>
#include <QDir>
#include "core/ProjectStore.h"

namespace halfstar {

// Big, clearly visible title-bar buttons (IntelliJ new UI)
static QToolButton* flatButton(Icons::Id icon, const QString& tip, QWidget* parent, bool checkable = false, bool transport = false) {
    auto* b = new QToolButton(parent);
    b->setIcon(Icons::get(icon));
    b->setIconSize(QSize(16, 16));
    b->setToolTip(tip);
    b->setCheckable(checkable);
    b->setFixedSize(transport ? 36 : 34, 30);
    b->setProperty(transport ? "transport" : "titleIcon", true);
    b->setFocusPolicy(Qt::NoFocus);
    return b;
}

TitleBar::TitleBar(QWidget* window) : QWidget(window), m_window(window) {
    setObjectName("titleBar");
    setAttribute(Qt::WA_StyledBackground);
    setFixedHeight(46);
    auto& a = App::get();
    auto* l = new QHBoxLayout(this);
    l->setContentsMargins(10, 0, 0, 0);
    l->setSpacing(4);

    // Logo: opens the project browser
    auto* logo = new QToolButton(this);
    logo->setIcon(QIcon(QStringLiteral(":/icons/halfstar.png")));
    logo->setIconSize(QSize(20, 20));
    logo->setFixedSize(34, 32);
    logo->setProperty("titleIcon", true);
    logo->setToolTip(QStringLiteral("Projects (Ctrl+Shift+O)"));
    logo->setFocusPolicy(Qt::NoFocus);
    connect(logo, &QToolButton::clicked, this, &TitleBar::homeRequested);
    m_logo = logo;
    l->addWidget(logo);

    m_menu = new QMenuBar(this);
    m_menu->setNativeMenuBar(false);
    l->addWidget(m_menu);
    l->addSpacing(6);
    auto* sep = new QFrame(this);
    sep->setProperty("vline", true);
    sep->setFixedHeight(20);
    l->addWidget(sep);
    l->addSpacing(6);

    // Project widget: name of the open project; click for recent projects
    m_project = new QToolButton(this);
    m_project->setObjectName("projectWidget");
    m_project->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_project->setLayoutDirection(Qt::RightToLeft);   // chevron on the right
    m_project->setIcon(Icons::get(Icons::Id::Down));
    m_project->setIconSize(QSize(11, 11));
    m_project->setPopupMode(QToolButton::InstantPopup);
    m_project->setFocusPolicy(Qt::NoFocus);
    m_project->setToolTip(QStringLiteral("Recent projects"));
    auto* projectMenu = new QMenu(m_project);
    connect(projectMenu, &QMenu::aboutToShow, this, [this, projectMenu] {
        projectMenu->clear();
        projectMenu->setLayoutDirection(Qt::LeftToRight);
        const auto list = ProjectStore::listProjects();
        int n = 0;
        for (const auto& info : list) {
            if (n++ == 8) break;
            const QString path = info.path;
            auto* act = projectMenu->addAction(info.title, this, [this, path] { emit openProjectRequested(path); });
            act->setToolTip(QDir::toNativeSeparators(path));
        }
        if (list.isEmpty()) projectMenu->addAction(QStringLiteral("No recent projects"))->setEnabled(false);
        projectMenu->addSeparator();
        projectMenu->addAction(QStringLiteral("New project…"), this, &TitleBar::newProjectRequested);
        projectMenu->addAction(QStringLiteral("All projects…"), this, &TitleBar::homeRequested);
        projectMenu->addAction(QStringLiteral("Project info…"), this, &TitleBar::projectInfoRequested);
    });
    m_project->setMenu(projectMenu);
    l->addWidget(m_project);
    l->addStretch(1);

    // Transport (centered)
    auto* transport = new QFrame(this);
    transport->setObjectName("transport");
    auto* tl = new QHBoxLayout(transport);
    tl->setContentsMargins(0, 0, 0, 0);
    tl->setSpacing(4);
    auto* stop = flatButton(Icons::Id::Stop, QStringLiteral("Stop — press twice to go back to the start"), transport, false, true);
    m_play = flatButton(Icons::Id::Play, QStringLiteral("Play / Pause (Space)"), transport, true, true);
    m_rec = flatButton(Icons::Id::Record, QStringLiteral("Arm recording on the selected audio track"), transport, true, true);
    m_rec->setObjectName("recordButton");
    tl->addWidget(stop);
    tl->addWidget(m_play);
    tl->addWidget(m_rec);
    m_position = new QLabel(transport);
    m_position->setObjectName("timeDisplay");
    m_position->setFont(Theme::monoFont(10, QFont::Medium));
    m_position->setMinimumWidth(104);
    m_position->setFixedHeight(30);
    m_position->setAlignment(Qt::AlignCenter);
    m_position->setToolTip(QStringLiteral("Position: bar . beat . step"));
    tl->addSpacing(8);
    tl->addWidget(m_position);
    m_bpm = new QDoubleSpinBox(transport);
    m_bpm->setRange(20, 400);
    m_bpm->setDecimals(1);
    m_bpm->setSuffix(QStringLiteral(" BPM"));
    m_bpm->setFixedSize(96, 30);
    m_bpm->setFocusPolicy(Qt::ClickFocus);
    m_bpm->setAlignment(Qt::AlignCenter);
    m_bpm->setToolTip(QStringLiteral("Tempo — scroll or type. Hip-hop ≈ 90, house ≈ 124, techno ≈ 130, trap ≈ 140"));
    tl->addWidget(m_bpm);
    m_loop = flatButton(Icons::Id::Loop, QStringLiteral("Loop the section"), transport, true, true);
    m_metro = flatButton(Icons::Id::Metronome, QStringLiteral("Metronome"), transport, true, true);
    tl->addSpacing(8);
    tl->addWidget(m_loop);
    tl->addWidget(m_metro);
    auto* meter = new Meter(transport, Qt::Horizontal);
    meter->setFixedSize(60, 8);
    meter->setToolTip(QStringLiteral("Master level"));
    tl->addSpacing(4);
    meter->setSource([](int c) { return App::get().engine().trackPeak(MASTER_ID, c); });
    tl->addWidget(meter);
    l->addWidget(transport);
    l->addStretch(1);

    auto* search = flatButton(Icons::Id::Search, QStringLiteral("Search commands (Ctrl+K)"), this);
    auto* gear = flatButton(Icons::Id::Gear, QStringLiteral("Settings (Ctrl+,)"), this);
    connect(search, &QToolButton::clicked, this, &TitleBar::searchRequested);
    connect(gear, &QToolButton::clicked, this, &TitleBar::settingsRequested);
    l->addWidget(search);
    l->addWidget(gear);
    l->addSpacing(8);

    // Window buttons
    auto caption = [this, l](Icons::Id icon, const QString& tip) {
        auto* b = new QToolButton(this);
        b->setIcon(Icons::get(icon));
        b->setIconSize(QSize(14, 14));
        b->setToolTip(tip);
        b->setProperty("caption", true);
        b->setFocusPolicy(Qt::NoFocus);
        b->setFixedSize(46, 46);
        l->addWidget(b);
        return b;
    };
    auto* min = caption(Icons::Id::WinMinimize, QStringLiteral("Minimize"));
    m_max = caption(Icons::Id::WinMaximize, QStringLiteral("Maximize"));
    auto* close = caption(Icons::Id::WinClose, QStringLiteral("Close"));
    m_min = min;
    m_close = close;
    close->setObjectName("closeButton");
    connect(min, &QToolButton::clicked, m_window, &QWidget::showMinimized);
    connect(m_max, &QToolButton::clicked, this, [this] { m_window->isMaximized() ? m_window->showNormal() : m_window->showMaximized(); });
    connect(close, &QToolButton::clicked, m_window, &QWidget::close);
    m_window->installEventFilter(this);

    // Transport actions
    auto& e = a.engine();
    connect(stop, &QToolButton::clicked, &e, &AudioEngine::stop);
    connect(m_play, &QToolButton::clicked, this, [] { App::get().engine().togglePlay(); });
    connect(m_rec, &QToolButton::toggled, this, [](bool on) {
        auto& a = App::get();
        int track = 0;
        {
            auto g = a.project().lock();
            const Track* t = a.project().track(a.selectedTrack());
            if (t && t->kind == TrackKind::Audio) track = t->id;
            else for (auto& o : a.project().tracks) if (o.kind == TrackKind::Audio) { track = o.id; break; }
        }
        a.engine().setRecordArmed(on, track);
        if (on) emit a.statusMessage(a.engine().hasInput()
            ? QStringLiteral("Recording armed: press Play to record on the audio track.")
            : QStringLiteral("No microphone found."));
    });
    connect(m_metro, &QToolButton::toggled, this, [](bool on) { App::get().engine().setMetronome(on); });
    connect(m_loop, &QToolButton::toggled, this, [](bool on) {
        auto& a = App::get();
        { auto g = a.project().lock(); if (a.project().looping == on) return; a.project().looping = on; }
        emit a.projectChanged();
    });
    connect(m_bpm, &QDoubleSpinBox::valueChanged, this, [](double v) {
        auto& a = App::get();
        { auto g = a.project().lock(); if (std::abs(a.project().bpm - v) < 1e-6) return; a.project().bpm = v; }
        a.engine().syncRuntime(); // re-stretch tempo-synced loops
    });
    connect(m_bpm, &QDoubleSpinBox::editingFinished, this, [] { App::get().commit(QStringLiteral("Tempo")); });
    connect(&e, &AudioEngine::transportChanged, this, &TitleBar::refreshTransport);
    connect(&a, &App::projectChanged, this, &TitleBar::refreshTransport);
    connect(&UiClock::instance(), &UiClock::tick, this, [this] {
        const double tick = App::get().engine().positionTicks();
        const int bar = int(tick) / TICKS_PER_BAR + 1;
        const int beat = int(tick) % TICKS_PER_BAR / PPQ + 1;
        const int step = int(tick) % PPQ / TICKS_PER_STEP + 1;
        m_position->setText(QStringLiteral("%1 . %2 . %3").arg(bar, 3, 10, QChar('0')).arg(beat).arg(step));
    });
    refreshTransport();
}

void TitleBar::refreshTransport() {
    auto& a = App::get();
    QSignalBlocker b1(m_play), b2(m_loop), b3(m_bpm), b4(m_metro);
    m_play->setChecked(a.engine().isPlaying());
    m_play->setIcon(Icons::get(a.engine().isPlaying() ? Icons::Id::Stop : Icons::Id::Play));
    m_metro->setChecked(a.engine().metronome());
    auto g = a.project().lock();
    m_loop->setChecked(a.project().looping);
    if (!m_bpm->hasFocus()) m_bpm->setValue(a.project().bpm);
}

void TitleBar::setProjectTitle(const QString& title) { m_project->setText(title); }

void TitleBar::updateMaximizeButton() {
    const bool max = m_window->isMaximized();
    m_max->setIcon(Icons::get(max ? Icons::Id::WinRestore : Icons::Id::WinMaximize));
    m_max->setToolTip(max ? QStringLiteral("Restore") : QStringLiteral("Maximize"));
}

bool TitleBar::eventFilter(QObject* o, QEvent* e) {
    if (o == m_window && e->type() == QEvent::WindowStateChange) updateMaximizeButton();
    return QWidget::eventFilter(o, e);
}

QList<QWidget*> TitleBar::interactiveWidgets() const {
    // Everything clickable in the bar; the rest of it drags the window
    QList<QWidget*> list;
    for (QWidget* w : findChildren<QWidget*>()) {
        if (w == m_min || w == m_max || w == m_close) continue;
        if (qobject_cast<QAbstractButton*>(w) || qobject_cast<QMenuBar*>(w) || qobject_cast<QAbstractSpinBox*>(w) ||
            w->objectName() == QStringLiteral("timeDisplay"))
            list << w;
    }
    return list;
}

} // namespace halfstar
