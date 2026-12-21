#include "MainWindow.h"
#include "ArrangementPanel.h"
#include "BrowserPanel.h"
#include "CommandPalette.h"
#include "SettingsDialog.h"
#include "PluginsDialog.h"
#include <QProcess>
#include <QComboBox>
#include <QCheckBox>
#include <QFormLayout>
#include "SponsorDialog.h"
#include "ExportDialog.h"
#include "InstrumentEditor.h"
#include "TitleBar.h"
#include "TrackActions.h"
#include "MixerPanel.h"
#include "PianoRollPanel.h"
#include "ProjectBrowser.h"
#include "SequencerPanel.h"
#include "Theme.h"
#include "core/App.h"
#include "core/ProjectStore.h"

#include <DockAreaWidget.h>
#include <DockManager.h>
#include <DockWidget.h>
#include <IconProvider.h>

#include <QAbstractSpinBox>
#include <QActionGroup>
#include <QApplication>
#include <QCloseEvent>
#include <QFileDialog>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QInputDialog>
#include <QLocale>
#include <QUrl>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QSettings>
#include <QShortcut>
#include <QStatusBar>
#include <QTextEdit>
#include <QTimer>
#include <QToolBar>
#include <QWindow>
#ifdef _WIN32
#include <windows.h>
#include <dwmapi.h>
#endif

namespace halfstar {

MainWindow::MainWindow() {
    setWindowIcon(QIcon(":/icons/halfstar.png"));
    // Custom title bar: the window draws its own frame
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
    resize(1500, 920);
    setMinimumSize(900, 560);

    m_titleBar = new TitleBar(this);
    setMenuWidget(m_titleBar);
    connect(m_titleBar, &TitleBar::searchRequested, this, &MainWindow::showCommandPalette);
    connect(m_titleBar, &TitleBar::settingsRequested, this, &MainWindow::showSettings);
    connect(m_titleBar, &TitleBar::homeRequested, this, &MainWindow::showHome);
    connect(m_titleBar, &TitleBar::newProjectRequested, this, [this] { showHome(); m_home->showNewProject(); });
    connect(m_titleBar, &TitleBar::projectInfoRequested, this, &MainWindow::showProjectInfo);
    connect(m_titleBar, &TitleBar::openProjectRequested, this, [this](const QString& path) {
        if (path == App::get().projectPath() || !maybeSave()) return;
        openFile(path);
    });

    buildDocks();
    buildMenus();

    auto& a = App::get();
    connect(&a, &App::titleChanged, this, &MainWindow::updateTitle);
    connect(this, &MainWindow::firstShown, this, [this] {
        const QString last = QSettings().value("project/last").toString();
        if (App::get().projectPath().isEmpty() && QSettings().value("ui/reopenLast", false).toBool() && QFileInfo::exists(last))
            openFile(last);
        else if (QSettings().value("ui/showHome", true).toBool() && App::get().projectPath().isEmpty()) showHome();
        SponsorDialog::showIfNeeded(this);
    });
    connect(&a, &App::statusMessage, this, [this](const QString& m) { statusBar()->showMessage(m, 8000); });
    connect(&a.engine(), &AudioEngine::recordingFinished, this, [this] {
        statusBar()->showMessage(QStringLiteral("Recording added to the audio track."), 6000);
    });
    connect(&a, &App::instrumentRequested, this, &MainWindow::openInstrument);
    connect(&a, &App::pianoRollRequested, this, [this] { m_pianoRoll->toggleView(true); m_pianoRoll->setAsCurrentTab(); });
    statusBar()->setSizeGripEnabled(false);
    statusBar()->showMessage(a.engine().isRunning()
        ? QStringLiteral("Ready · Audio output: %1 · %2 Hz").arg(a.engine().deviceName()).arg(int(a.engine().sampleRate()))
        : QStringLiteral("No audio output found: playback is disabled, export still works."));
    qApp->installEventFilter(this);
    updateTitle();

    QSettings s;
    restoreGeometry(s.value("ui/geometry").toByteArray());
    const QByteArray st = s.value("ui/layout").toByteArray();
    if (!st.isEmpty()) m_docks->restoreState(st);
}

MainWindow::~MainWindow() { qApp->removeEventFilter(this); }

ads::CDockWidget* MainWindow::addPanel(QWidget* w, const QString& title, const QString& objectName, Icons::Id icon) {
    auto* d = new ads::CDockWidget(title);
    d->setObjectName(objectName);
    d->setWidget(w, ads::CDockWidget::ForceNoScrollArea);
    d->setIcon(Icons::get(icon));
    // Everything lives in tabs of this window: closable (Window menu brings them back), never floating
    d->setFeature(ads::CDockWidget::DockWidgetFloatable, false);
    d->setFeature(ads::CDockWidget::DockWidgetClosable, true);
    m_panels << d;
    return d;
}

void MainWindow::buildDocks() {
    ads::CDockManager::setConfigFlags(ads::CDockManager::DefaultOpaqueConfig);
    ads::CDockManager::setConfigFlag(ads::CDockManager::FocusHighlighting, false);
    ads::CDockManager::setConfigFlag(ads::CDockManager::AllTabsHaveCloseButton, true);
    ads::CDockManager::setConfigFlag(ads::CDockManager::DockAreaHasUndockButton, false);
    ads::CDockManager::setConfigFlag(ads::CDockManager::DockAreaHasTabsMenuButton, true);
    ads::CDockManager::setConfigFlag(ads::CDockManager::DockAreaHasCloseButton, false);
    ads::CDockManager::setConfigFlag(ads::CDockManager::EqualSplitOnInsertion, true);
    ads::CDockManager::setConfigFlag(ads::CDockManager::TabCloseButtonIsToolButton, true);
    ads::CDockManager::iconProvider().registerCustomIcon(ads::TabCloseIcon, Icons::get(Icons::Id::WinClose));
    ads::CDockManager::iconProvider().registerCustomIcon(ads::DockAreaMenuIcon, Icons::get(Icons::Id::Down));
    ads::CDockManager::iconProvider().registerCustomIcon(ads::DockAreaCloseIcon, Icons::get(Icons::Id::WinClose));
    m_docks = new ads::CDockManager(this);
    m_docks->setStyleSheet(QString()); // the global theme applies

    auto* browser = addPanel(new BrowserPanel, QStringLiteral("Browser"), "browser", Icons::Id::Folder);
    auto* arrangement = addPanel(new ArrangementPanel, QStringLiteral("Arrangement"), "arrangement", Icons::Id::Song);
    auto* sequencer = addPanel(new SequencerPanel, QStringLiteral("Sequencer"), "sequencer", Icons::Id::Grid);
    m_pianoRoll = addPanel(new PianoRollPanel, QStringLiteral("Piano roll"), "pianoroll", Icons::Id::Piano);
    auto* mixer = addPanel(new MixerPanel, QStringLiteral("Mixer"), "mixer", Icons::Id::Mixer);

    // One window, tabs: the browser on the left, everything else in the main tab area
    m_mainArea = m_docks->addDockWidget(ads::CenterDockWidgetArea, arrangement);
    m_docks->addDockWidgetTabToArea(sequencer, m_mainArea);
    m_docks->addDockWidgetTabToArea(m_pianoRoll, m_mainArea);
    m_docks->addDockWidgetTabToArea(mixer, m_mainArea);
    auto* left = m_docks->addDockWidget(ads::LeftDockWidgetArea, browser);
    sequencer->setAsCurrentTab();
    m_docks->setSplitterSizes(left, { 260, 1240 });
    m_defaultState = m_docks->saveState();
}

void MainWindow::openInstrument(int trackId) {
    const QString name = QStringLiteral("instrument-%1").arg(trackId);
    if (auto* d = m_docks->findDockWidget(name)) {
        d->toggleView(true);
        d->setAsCurrentTab();
        return;
    }
    QString title;
    {
        auto& a = App::get();
        auto g = a.project().lock();
        const Track* t = a.project().track(trackId);
        if (!t || !t->isInstrument()) return;
        title = t->name;
    }
    auto* editor = new InstrumentEditor(trackId);
    auto* d = new ads::CDockWidget(title);
    d->setObjectName(name);
    d->setWidget(editor, ads::CDockWidget::ForceNoScrollArea);
    d->setIcon(Icons::get(Icons::Id::Plugin));
    d->setFeature(ads::CDockWidget::DockWidgetFloatable, false);
    d->setFeature(ads::CDockWidget::DockWidgetClosable, true);
    d->setFeature(ads::CDockWidget::DockWidgetDeleteOnClose, true);
    connect(editor, &InstrumentEditor::titleChanged, d, &ads::CDockWidget::setWindowTitle);
    connect(editor, &InstrumentEditor::trackRemoved, d, [d] { d->closeDockWidget(); });
    // Open next to the other tabs of the main area (or wherever the arrangement is)
    ads::CDockAreaWidget* area = m_mainArea;
    if (auto* arr = m_docks->findDockWidget(QStringLiteral("arrangement")); arr && !arr->isClosed()) area = arr->dockAreaWidget();
    bool areaAlive = false;
    for (auto* a : m_docks->openedDockAreas()) areaAlive |= a == area;
    if (area && areaAlive) m_docks->addDockWidgetTabToArea(d, area);
    else m_docks->addDockWidget(ads::CenterDockWidgetArea, d);
    d->setAsCurrentTab();
}

void MainWindow::showPanel(const QString& objectName) {
    if (auto* d = m_docks->findDockWidget(objectName)) { d->toggleView(true); d->setAsCurrentTab(); }
}

void MainWindow::resetLayout() {
    for (auto* d : m_docks->dockWidgetsMap())
        if (d->objectName().startsWith(QStringLiteral("instrument-"))) d->closeDockWidget();
    m_docks->restoreState(m_defaultState);
    for (auto* d : m_panels) d->toggleView(true);
}

void MainWindow::buildMenus() {
    auto& a = App::get();
    auto* file = m_titleBar->menuBar()->addMenu(QStringLiteral("&File"));
    file->addAction(QStringLiteral("New project…"), QKeySequence::New, this, [this] { if (maybeSave()) showHome(); });
    file->addAction(QStringLiteral("Projects…"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_O), this, &MainWindow::showHome);
    file->addAction(QStringLiteral("Open file…"), QKeySequence::Open, this, [this] {
        if (!maybeSave()) return;
        QString f = QFileDialog::getOpenFileName(this, QStringLiteral("Open project"), App::projectsDir(),
                                                 QStringLiteral("Halfstar Studio projects (*.hstudio)"));
        if (!f.isEmpty()) openFile(f);
    });
    file->addSeparator();
    file->addAction(QStringLiteral("Save"), QKeySequence::Save, this, [this] { save(false); });
    file->addAction(QStringLiteral("Save as new project…"), QKeySequence::SaveAs, this, [this] { save(true); });
    file->addAction(QStringLiteral("Project info…"), QKeySequence(Qt::CTRL | Qt::Key_I), this, &MainWindow::showProjectInfo);
    file->addAction(QStringLiteral("Versions…"), this, &MainWindow::showVersions);
    file->addAction(QStringLiteral("Show project folder"), this, [] {
        const QString p = App::get().projectPath();
        QDesktopServices::openUrl(QUrl::fromLocalFile(p.isEmpty() ? App::projectsDir() : QFileInfo(p).absolutePath()));
    });
    file->addSeparator();
    file->addAction(QStringLiteral("Export (WAV / MP3 / stems)…"), QKeySequence(Qt::CTRL | Qt::Key_E), this, [this] {
        ExportDialog d(this);
        d.exec();
    });
    file->addSeparator();
    file->addAction(QStringLiteral("Quit"), QKeySequence::Quit, this, &QWidget::close);

    auto* edit = m_titleBar->menuBar()->addMenu(QStringLiteral("&Edit"));
    auto* undo = edit->addAction(QStringLiteral("Undo"), QKeySequence::Undo, &a, &App::undo);
    auto* redo = edit->addAction(QStringLiteral("Redo"), QKeySequence(Qt::CTRL | Qt::Key_Y), &a, &App::redo);
    edit->addSeparator();
    edit->addAction(QStringLiteral("Settings…"), QKeySequence(Qt::CTRL | Qt::Key_Comma), this, &MainWindow::showSettings);
    auto upd = [undo, redo] { undo->setEnabled(App::get().canUndo()); redo->setEnabled(App::get().canRedo()); };
    connect(&a, &App::historyChanged, this, upd);
    upd();

    auto* window = m_titleBar->menuBar()->addMenu(QStringLiteral("&Window"));
    const QKeySequence keys[] = { Qt::Key_F8, Qt::Key_F5, Qt::Key_F6, Qt::Key_F7, Qt::Key_F9 };
    for (int i = 0; i < m_panels.size(); ++i) {
        auto* d = m_panels[i];
        QAction* act = window->addAction(d->icon(), d->windowTitle());
        act->setShortcut(keys[i]);
        act->setCheckable(true);
        connect(window, &QMenu::aboutToShow, act, [act, d] { act->setChecked(!d->isClosed()); });
        connect(act, &QAction::triggered, this, [d] { d->toggleView(true); d->setAsCurrentTab(); d->raise(); });
    }
    auto* instruments = window->addMenu(QStringLiteral("Instruments"));
    connect(instruments, &QMenu::aboutToShow, this, [instruments] {
        instruments->clear();
        auto& a = App::get();
        auto g = a.project().lock();
        for (auto& t : a.project().tracks)
            if (t.isInstrument()) {
                const int id = t.id;
                instruments->addAction(t.name, [id] { App::get().openInstrument(id); });
            }
        if (instruments->isEmpty()) instruments->addAction(QStringLiteral("No instrument track"))->setEnabled(false);
    });
    window->addAction(QStringLiteral("Close instrument tabs"), this, [this] {
        for (auto* d : m_docks->dockWidgetsMap())
            if (d->objectName().startsWith(QStringLiteral("instrument-"))) d->closeDockWidget();
    });
    window->addSeparator();
    window->addAction(QStringLiteral("Command palette…"), QKeySequence(Qt::CTRL | Qt::Key_K), this, &MainWindow::showCommandPalette);
    window->addAction(QStringLiteral("Reset layout"), this, &MainWindow::resetLayout);
    auto* themes = window->addMenu(QStringLiteral("Appearance"));
    auto* grp = new QActionGroup(this);
    for (const QString& n : Theme::instance().modes()) {
        QAction* act = themes->addAction(n == QStringLiteral("System") ? QStringLiteral("Follow the system") : n);
        act->setCheckable(true);
        act->setChecked(n == Theme::instance().mode());
        grp->addAction(act);
        connect(act, &QAction::triggered, this, [n] { Theme::instance().apply(n); });
    }

    auto* tools = m_titleBar->menuBar()->addMenu(QStringLiteral("&Tools"));
    tools->addAction(QStringLiteral("Plugins…"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_P), this, [this] {
        PluginsDialog d(this);
        Theme::styleWindow(&d);
        connect(&d, &PluginsDialog::restartRequested, this, [this] {
            if (!maybeSave()) return;
            QProcess::startDetached(QCoreApplication::applicationFilePath(), {});
            QTimer::singleShot(0, qApp, &QApplication::quit);
        });
        d.exec();
    });

    auto* help = m_titleBar->menuBar()->addMenu(QStringLiteral("&Help"));
    help->addAction(QStringLiteral("Getting started and shortcuts"), QKeySequence(Qt::Key_F1), this, &MainWindow::showShortcuts);
    help->addAction(QStringLiteral("Support Halfstar Studio (GitHub Sponsors)…"), this, [this] {
        SponsorDialog d(this);
        Theme::styleWindow(&d);
        d.exec();
    });
    help->addAction(QStringLiteral("About Halfstar Studio"), this, &MainWindow::showAbout);

    // Space: play / stop
    auto* space = new QShortcut(QKeySequence(Qt::Key_Space), this);
    space->setContext(Qt::ApplicationShortcut);
    connect(space, &QShortcut::activated, this, [] { App::get().engine().togglePlay(); });
}

void MainWindow::showSettings() {
    SettingsDialog d(this);
    Theme::styleWindow(&d);
    d.exec();
}

void MainWindow::showHome() {
    if (!m_home) {
        m_home = new HomePage(this);
        connect(m_home, &HomePage::closeRequested, this, [this] { m_home->hide(); });
        connect(m_home, &HomePage::openRequested, this, [this](const QString& path) {
            if (path != App::get().projectPath() && !maybeSave()) return;
            if (path == App::get().projectPath() || openFile(path)) m_home->hide();
        });
        connect(m_home, &HomePage::createRequested, this, [this](const QString& name, const QString& templateId) {
            if (!maybeSave()) return;
            QString err;
            const QString path = ProjectStore::createProject(name, templateId, &err);
            if (path.isEmpty()) { QMessageBox::warning(this, QStringLiteral("New project"), err); return; }
            if (openFile(path)) m_home->hide();
        });
    }
    m_home->reload();
    m_home->setGeometry(0, m_titleBar->height(), width(), height() - m_titleBar->height());
    m_home->show();
    m_home->raise();
    m_home->setFocus();
    emit homeRequested();
}

void MainWindow::showProjectInfo() {
    ProjectInfoDialog d(QString(), this);
    Theme::styleWindow(&d);
    d.exec();
}

void MainWindow::showVersions() {
    VersionsDialog d(this);
    Theme::styleWindow(&d);
    connect(&d, &VersionsDialog::restoreRequested, this, [this](const QString& version) {
        QString err;
        const QString path = App::get().projectPath();
        if (!App::get().openProject(path, &err, version)) QMessageBox::warning(this, QStringLiteral("Versions"), err);
        else statusBar()->showMessage(QStringLiteral("Version restored. Save to keep it."), 6000);
    });
    d.exec();
}

void MainWindow::resizeEvent(QResizeEvent* e) {
    QMainWindow::resizeEvent(e);
    if (m_home && m_home->isVisible())
        m_home->setGeometry(0, m_titleBar->height(), width(), height() - m_titleBar->height());
}

void MainWindow::showCommandPalette() {
    QList<Command> cmds;
    std::function<void(QMenu*, const QString&)> collect = [&](QMenu* menu, const QString& cat) {
        for (QAction* a : menu->actions()) {
            if (a->isSeparator() || !a->isEnabled()) continue;
            if (a->menu()) { collect(a->menu(), cat + " › " + a->text().remove('&')); continue; }
            cmds.append({ a->text().remove('&'), cat, a->shortcut().toString(QKeySequence::NativeText), [a] { a->trigger(); } });
        }
    };
    for (QAction* top : m_titleBar->menuBar()->actions())
        if (top->menu()) collect(top->menu(), top->text().remove('&'));
    for (auto& c : m_extraCommands) cmds.append(c);
    CommandPalette p(cmds, this);
    p.exec();
}

void MainWindow::showEvent(QShowEvent* e) {
    QMainWindow::showEvent(e);
#ifdef _WIN32
    // Frameless window: keep the system shadow and Windows 11 rounded corners
    HWND hwnd = reinterpret_cast<HWND>(winId());
    const MARGINS shadow = { 1, 1, 1, 1 };
    DwmExtendFrameIntoClientArea(hwnd, &shadow);
    const int round = 2; // DWMWCP_ROUND
    DwmSetWindowAttribute(hwnd, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &round, sizeof(round));
#endif
    if (m_firstShow) {
        m_firstShow = false;
        if (!qApp->property("automation").toBool())
            QTimer::singleShot(450, this, [this] { emit firstShown(); });
    }
}

void MainWindow::updateTitle() {
    auto& a = App::get();
    QString t;
    { auto g = a.project().lock(); t = a.project().title; }
    setWindowTitle(QStringLiteral("%1%2 — Halfstar Studio").arg(t, a.isModified() ? QStringLiteral(" •") : QString()));
    m_titleBar->setProjectTitle(t + (a.isModified() ? QStringLiteral(" •") : QString()));
}

bool MainWindow::openFile(const QString& path) {
    QString err;
    QString source = path;
    const QFileInfo autosave(ProjectStore::autosavePath(path));
    if (autosave.exists() && autosave.lastModified() > QFileInfo(path).lastModified()) {
        auto r = QMessageBox::question(this, QStringLiteral("Recover unsaved changes?"),
            QStringLiteral("An autosave from %1 is newer than the last save of this project.\n\nOpen the autosaved version?")
                .arg(QLocale().toString(autosave.lastModified(), QLocale::ShortFormat)),
            QMessageBox::Yes | QMessageBox::No);
        if (r == QMessageBox::Yes) source = autosave.absoluteFilePath();
    }
    if (!App::get().openProject(path, &err, source)) {
        QMessageBox::warning(this, QStringLiteral("Open"), QStringLiteral("Could not open the project:\n%1").arg(err));
        return false;
    }
    QSettings().setValue("project/last", path);
    statusBar()->showMessage(QStringLiteral("Opened %1").arg(QFileInfo(path).fileName()), 5000);
    return true;
}

bool MainWindow::save(bool saveAs) {
    auto& a = App::get();
    QString err;
    if (saveAs || a.projectPath().isEmpty()) {
        QString title;
        { auto g = a.project().lock(); title = a.project().title; }
        bool ok = false;
        const QString name = QInputDialog::getText(this, saveAs ? QStringLiteral("Save as new project") : QStringLiteral("Save project"),
                                                   QStringLiteral("Project name:"), QLineEdit::Normal,
                                                   saveAs ? title + QStringLiteral(" copy") : title, &ok);
        if (!ok || name.trimmed().isEmpty()) return false;
        if (!a.saveAsNew(name, &err)) { QMessageBox::warning(this, QStringLiteral("Save"), err); return false; }
    } else if (!a.saveProject(a.projectPath(), &err)) {
        QMessageBox::warning(this, QStringLiteral("Save"), err);
        return false;
    }
    statusBar()->showMessage(QStringLiteral("Saved to %1").arg(QDir::toNativeSeparators(QFileInfo(a.projectPath()).absolutePath())), 5000);
    return true;
}

bool MainWindow::maybeSave() {
    if (!App::get().isModified()) return true;
    auto r = QMessageBox::question(this, QStringLiteral("Halfstar Studio"),
                                   QStringLiteral("The project has unsaved changes. Save before continuing?"),
                                   QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
    if (r == QMessageBox::Cancel) return false;
    if (r == QMessageBox::Save) return save(false);
    return true;
}

void MainWindow::closeEvent(QCloseEvent* e) {
    if (!maybeSave()) { e->ignore(); return; }
    QSettings s;
    s.setValue("ui/geometry", saveGeometry());
    s.setValue("ui/layout", m_docks->saveState());
    App::get().engine().stop();
    e->accept();
}

// Computer-keyboard piano. On Windows we read the physical key position
// (scan code), so it works the same on QWERTY, AZERTY and QWERTZ layouts:
//   bottom row  Z X C V B N M ,   white keys from C   (S D G H J = black keys)
//   top row     Q W E R T Y U I O P   one octave higher
static int scanCodeToSemitone(quint32 sc) {
    switch (sc) {
    case 0x2C: return 0;  case 0x1F: return 1;  case 0x2D: return 2;  case 0x20: return 3;
    case 0x2E: return 4;  case 0x2F: return 5;  case 0x22: return 6;  case 0x30: return 7;
    case 0x23: return 8;  case 0x31: return 9;  case 0x24: return 10; case 0x32: return 11;
    case 0x33: return 12;
    case 0x10: return 12; case 0x03: return 13; case 0x11: return 14; case 0x04: return 15;
    case 0x12: return 16; case 0x13: return 17; case 0x06: return 18; case 0x14: return 19;
    case 0x07: return 20; case 0x15: return 21; case 0x08: return 22; case 0x16: return 23;
    case 0x17: return 24; case 0x18: return 26; case 0x19: return 28;
    default: return -1;
    }
}

// Fallback for other platforms: QWERTY letters
static int keyToSemitone(int key) {
    switch (key) {
    case Qt::Key_Z: return 0;  case Qt::Key_S: return 1;  case Qt::Key_X: return 2;  case Qt::Key_D: return 3;
    case Qt::Key_C: return 4;  case Qt::Key_V: return 5;  case Qt::Key_G: return 6;  case Qt::Key_B: return 7;
    case Qt::Key_H: return 8;  case Qt::Key_N: return 9;  case Qt::Key_J: return 10; case Qt::Key_M: return 11;
    case Qt::Key_Q: return 12; case Qt::Key_W: return 14; case Qt::Key_E: return 16; case Qt::Key_R: return 17;
    case Qt::Key_T: return 19; case Qt::Key_Y: return 21; case Qt::Key_U: return 23; case Qt::Key_I: return 24;
    case Qt::Key_O: return 26; case Qt::Key_P: return 28;
    default: return -1;
    }
}

// Window edges of the frameless window: resize cursor and native resize
Qt::Edges MainWindow::edgesAt(const QPoint& globalPos) const {
    if (isMaximized() || isFullScreen()) return {};
    const QRect r = frameGeometry();
    const int m = 6;
    Qt::Edges e;
    if (globalPos.x() <= r.left() + m) e |= Qt::LeftEdge;
    if (globalPos.x() >= r.right() - m) e |= Qt::RightEdge;
    if (globalPos.y() <= r.top() + m) e |= Qt::TopEdge;
    if (globalPos.y() >= r.bottom() - m) e |= Qt::BottomEdge;
    return e;
}

bool MainWindow::eventFilter(QObject* obj, QEvent* ev) {
    if (ev->type() == QEvent::MouseMove || ev->type() == QEvent::MouseButtonPress) {
        auto* w = qobject_cast<QWidget*>(obj);
        if (w && w->window() == this) {
            auto* me = static_cast<QMouseEvent*>(ev);
            const Qt::Edges edges = edgesAt(me->globalPosition().toPoint());
            if (ev->type() == QEvent::MouseButtonPress && edges && me->button() == Qt::LeftButton && windowHandle()) {
                windowHandle()->startSystemResize(edges);
                return true;
            }
            if (ev->type() == QEvent::MouseMove && me->buttons() == Qt::NoButton) {
                Qt::CursorShape shape = Qt::ArrowCursor;
                if ((edges & Qt::LeftEdge && edges & Qt::TopEdge) || (edges & Qt::RightEdge && edges & Qt::BottomEdge)) shape = Qt::SizeFDiagCursor;
                else if ((edges & Qt::RightEdge && edges & Qt::TopEdge) || (edges & Qt::LeftEdge && edges & Qt::BottomEdge)) shape = Qt::SizeBDiagCursor;
                else if (edges & (Qt::LeftEdge | Qt::RightEdge)) shape = Qt::SizeHorCursor;
                else if (edges & (Qt::TopEdge | Qt::BottomEdge)) shape = Qt::SizeVerCursor;
                if (edges) { if (!m_edgeCursor) { QApplication::setOverrideCursor(shape); m_edgeCursor = true; } else QApplication::changeOverrideCursor(shape); }
                else if (m_edgeCursor) { QApplication::restoreOverrideCursor(); m_edgeCursor = false; }
            }
        }
        return QMainWindow::eventFilter(obj, ev);
    }
    if (ev->type() != QEvent::KeyPress && ev->type() != QEvent::KeyRelease) return QMainWindow::eventFilter(obj, ev);
    auto* ke = static_cast<QKeyEvent*>(ev);
    QWidget* fw = QApplication::focusWidget();
    if (qobject_cast<QLineEdit*>(fw) || qobject_cast<QAbstractSpinBox*>(fw) || qobject_cast<QTextEdit*>(fw))
        return QMainWindow::eventFilter(obj, ev);
    if (ke->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)) return QMainWindow::eventFilter(obj, ev);
#ifdef _WIN32
    const int semi = scanCodeToSemitone(ke->nativeScanCode());
#else
    const int semi = keyToSemitone(ke->key());
#endif
    if (semi < 0) return QMainWindow::eventFilter(obj, ev);
    if (ke->isAutoRepeat()) return true;
    auto& a = App::get();
    const int ch = a.selectedTrack();
    int base;
    {
        auto g = a.project().lock();
        base = (defaultKey(ch) / 12) * 12;
    }
    const int key = std::clamp(base + semi, 0, 127);
    if (ev->type() == QEvent::KeyPress) {
        if (m_heldKeys.contains(key)) return true;
        m_heldKeys.insert(key);
        a.engine().liveNote(ch, key, 0.85f, true);
    } else {
        m_heldKeys.remove(key);
        a.engine().liveNote(ch, key, 0.f, false);
    }
    return true;
}

void MainWindow::showShortcuts() {
    QMessageBox box(this);
    box.setWindowTitle(QStringLiteral("Getting started"));
    box.setTextFormat(Qt::RichText);
    box.setText(QStringLiteral(
        "<h3>Make a track in 5 steps</h3>"
        "<ol>"
        "<li><b>Tracks</b>: every track is a row in the Sequencer, a lane in the Arrangement and a strip in the Mixer.</li>"
        "<li><b>Sequencer</b>: click the cells to place kicks, claps and hi-hats on the loop section. Right-click a step for a <i>roll</i>.</li>"
        "<li><b>Piano roll</b>: double-click a clip in the Arrangement to draw melodies and bass lines.</li>"
        "<li><b>Arrangement</b>: Ctrl+D duplicates a clip as a linked copy (edit one, all follow). Drag the lower part of the ruler to set the loop section.</li>"
        "<li><b>Mixer</b>, then <b>File › Export</b>: WAV, MP3 and stems.</li>"
        "</ol>"
        "<h3>Shortcuts</h3>"
        "<table cellspacing=6>"
        "<tr><td><b>Space</b></td><td>Play / stop</td></tr>"
        "<tr><td><b>Ctrl+Z / Ctrl+Y</b></td><td>Undo / redo</td></tr>"
        "<tr><td><b>Ctrl+S</b></td><td>Save</td></tr>"
        "<tr><td><b>Ctrl+E</b></td><td>Export</td></tr>"
        "<tr><td><b>F5 / F6 / F7 / F9 / F8</b></td><td>Arrangement / Sequencer / Piano roll / Mixer / Browser</td></tr>"
        "<tr><td><b>Bottom letter row</b></td><td>Play the selected instrument (white keys from C, black keys on the row above)</td></tr>"
        "<tr><td><b>Top letter row</b></td><td>One octave higher</td></tr>"
        "</table>"));
    box.exec();
}

void MainWindow::showAbout() {
    QMessageBox::about(this, QStringLiteral("Halfstar Studio"),
        QStringLiteral("<h2>Halfstar Studio %1</h2>"
                       "<p>A free and open-source music production workstation.</p>"
                       "<p>Licensed under the Apache License 2.0.<br>"
                       "Built with Qt, Qt Advanced Docking System, miniaudio, Signalsmith Stretch, LAME and the VST3 SDK.</p>")
            .arg(QStringLiteral(HALFSTAR_VERSION)));
}

} // namespace halfstar
