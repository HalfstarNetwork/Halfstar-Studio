#include "MainWindow.h"
#include "ArrangementPanel.h"
#include "BrowserPanel.h"
#include "CommandPalette.h"
#include "SettingsDialog.h"
#include "audio/MidiInput.h"
#include <QComboBox>
#include <QCheckBox>
#include <QFormLayout>
#include "SponsorDialog.h"
#include "ExportDialog.h"
#include "InspectorPanel.h"
#include "MixerPanel.h"
#include "PianoRollPanel.h"
#include "ProjectBrowser.h"
#include "SequencerPanel.h"
#include "Theme.h"
#include "TransportBar.h"
#include "core/App.h"
#include "core/ProjectStore.h"

#include <DockAreaWidget.h>
#include <DockManager.h>
#include <DockWidget.h>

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

namespace halfstar {

MainWindow::MainWindow() {
    setWindowIcon(QIcon(":/icons/halfstar.png"));
    resize(1500, 920);

    // Fixed transport bar at the top
    auto* tb = new QToolBar(QStringLiteral("Transport"), this);
    tb->setMovable(false);
    tb->setFloatable(false);
    auto* transport = new TransportBar(tb);
    tb->addWidget(transport);
    tb->setStyleSheet(QStringLiteral("QToolBar{border:none;padding:0;}"));
    connect(transport, &TransportBar::searchRequested, this, &MainWindow::showCommandPalette);
    connect(transport, &TransportBar::settingsRequested, this, &MainWindow::showSettings);
    connect(transport, &TransportBar::homeRequested, this, &MainWindow::showHome);
    tb->setObjectName("transport");
    addToolBar(Qt::TopToolBarArea, tb);

    buildDocks();
    buildMenus();
    setupMidi();

    auto& a = App::get();
    connect(&a, &App::titleChanged, this, &MainWindow::updateTitle);
    connect(this, &MainWindow::firstShown, this, [this] {
        if (QSettings().value("ui/showHome", true).toBool() && App::get().projectPath().isEmpty()) showHome();
        SponsorDialog::showIfNeeded(this);
    });
    connect(&Theme::instance(), &Theme::changed, this, [this] { Theme::styleWindow(this); });
    connect(&a, &App::statusMessage, this, [this](const QString& m) { statusBar()->showMessage(m, 8000); });
    connect(&a.engine(), &AudioEngine::recordingFinished, this, [this] {
        statusBar()->showMessage(QStringLiteral("Vocal take added to the Arrangement."), 6000);
    });
    statusBar()->showMessage(a.engine().isRunning()
        ? QStringLiteral("Ready · Audio output: %1 · %2 Hz").arg(a.engine().deviceName()).arg(int(a.engine().sampleRate()))
        : QStringLiteral("No audio output found: playback is disabled, export still works."));
    qApp->installEventFilter(this);
    updateTitle();

    QSettings s;
    restoreGeometry(s.value("ui/geometry").toByteArray());
    const QByteArray st = s.value("ui/docks").toByteArray();
    if (!st.isEmpty()) m_docks->restoreState(st);
}

MainWindow::~MainWindow() { qApp->removeEventFilter(this); }

ads::CDockWidget* MainWindow::addPanel(QWidget* w, const QString& title, const QString& objectName) {
    auto* d = new ads::CDockWidget(title);
    d->setObjectName(objectName);
    d->setWidget(w, ads::CDockWidget::ForceNoScrollArea);
    // No floating windows: everything stays docked in tabs
    d->setFeature(ads::CDockWidget::DockWidgetFloatable, false);
    // No close buttons either: panels can't get lost (the View menu brings them back)
    d->setFeature(ads::CDockWidget::DockWidgetClosable, false);
    m_panels << d;
    return d;
}

void MainWindow::buildDocks() {
    ads::CDockManager::setConfigFlags(ads::CDockManager::DefaultOpaqueConfig);
    ads::CDockManager::setConfigFlag(ads::CDockManager::FocusHighlighting, true);
    ads::CDockManager::setConfigFlag(ads::CDockManager::AllTabsHaveCloseButton, false);
    ads::CDockManager::setConfigFlag(ads::CDockManager::DockAreaHasUndockButton, false);
    ads::CDockManager::setConfigFlag(ads::CDockManager::DockAreaHasTabsMenuButton, false);
    ads::CDockManager::setConfigFlag(ads::CDockManager::DockAreaHasCloseButton, false);
    ads::CDockManager::setConfigFlag(ads::CDockManager::ActiveTabHasCloseButton, false);
    ads::CDockManager::setConfigFlag(ads::CDockManager::EqualSplitOnInsertion, true);
    m_docks = new ads::CDockManager(this);
    m_docks->setStyleSheet(QString()); // the global theme applies

    auto* browser = addPanel(new BrowserPanel, QStringLiteral("Browser"), "browser");
    auto* arrangement = addPanel(new ArrangementPanel, QStringLiteral("Arrangement"), "arrangement");
    auto* pianoRoll = addPanel(new PianoRollPanel, QStringLiteral("Piano roll"), "pianoroll");
    auto* sequencer = addPanel(new SequencerPanel, QStringLiteral("Sequencer"), "sequencer");
    auto* mixer = addPanel(new MixerPanel, QStringLiteral("Mixer"), "mixer");
    auto* inspector = addPanel(new InspectorPanel, QStringLiteral("Instrument"), "inspector");

    // Layout: browser on the left, arrangement/piano roll in the center,
    // sequencer/mixer at the bottom, instrument settings on the right
    auto* center = m_docks->addDockWidget(ads::CenterDockWidgetArea, arrangement);
    m_docks->addDockWidgetTabToArea(pianoRoll, center);
    auto* left = m_docks->addDockWidget(ads::LeftDockWidgetArea, browser);
    auto* bottom = m_docks->addDockWidget(ads::BottomDockWidgetArea, sequencer, center);
    m_docks->addDockWidgetTabToArea(mixer, bottom);
    auto* right = m_docks->addDockWidget(ads::RightDockWidgetArea, inspector);
    arrangement->setAsCurrentTab();
    sequencer->setAsCurrentTab();
    (void)left; (void)right;
    m_docks->setSplitterSizes(left, { 250, 960, 370 });
    m_docks->setSplitterSizes(center, { 520, 330 });
    m_defaultState = m_docks->saveState();

    // Selecting an instrument always brings its settings panel back
    connect(&App::get(), &App::channelSelected, this, [inspector] { inspector->toggleView(true); });
}

void MainWindow::resetLayout() { m_docks->restoreState(m_defaultState); for (auto* d : m_panels) d->toggleView(true); }

void MainWindow::buildMenus() {
    auto& a = App::get();
    auto* file = menuBar()->addMenu(QStringLiteral("&File"));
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

    auto* edit = menuBar()->addMenu(QStringLiteral("&Edit"));
    auto* undo = edit->addAction(QStringLiteral("Undo"), QKeySequence::Undo, &a, &App::undo);
    auto* redo = edit->addAction(QStringLiteral("Redo"), QKeySequence(Qt::CTRL | Qt::Key_Y), &a, &App::redo);
    edit->addSeparator();
    edit->addAction(QStringLiteral("Settings…"), QKeySequence(Qt::CTRL | Qt::Key_Comma), this, &MainWindow::showSettings);
    auto upd = [undo, redo] { undo->setEnabled(App::get().canUndo()); redo->setEnabled(App::get().canRedo()); };
    connect(&a, &App::historyChanged, this, upd);
    upd();

    auto* view = menuBar()->addMenu(QStringLiteral("&View"));
    const QKeySequence keys[] = { Qt::Key_F8, Qt::Key_F5, Qt::Key_F7, Qt::Key_F6, Qt::Key_F9, Qt::Key_F10 };
    for (int i = 0; i < m_panels.size(); ++i) {
        auto* d = m_panels[i];
        QAction* act = view->addAction(d->windowTitle());
        act->setShortcut(keys[i]);
        connect(act, &QAction::triggered, this, [d] { d->toggleView(true); d->setAsCurrentTab(); d->raise(); });
    }
    view->addSeparator();
    view->addAction(QStringLiteral("Command palette…"), QKeySequence(Qt::CTRL | Qt::Key_K), this, &MainWindow::showCommandPalette);
    view->addAction(QStringLiteral("Reset layout"), this, &MainWindow::resetLayout);
    auto* themes = view->addMenu(QStringLiteral("Theme"));
    auto* grp = new QActionGroup(this);
    for (const QString& n : Theme::instance().modes()) {
        QAction* act = themes->addAction(n);
        act->setCheckable(true);
        act->setChecked(n == Theme::instance().mode());
        grp->addAction(act);
        connect(act, &QAction::triggered, this, [n] { Theme::instance().apply(n); });
    }

    auto* help = menuBar()->addMenu(QStringLiteral("&Help"));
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
        connect(m_home, &HomePage::createRequested, this, [this](const QString& name, TemplateStyle style) {
            if (!maybeSave()) return;
            QString err;
            const QString path = ProjectStore::createProject(name, style, &err);
            if (path.isEmpty()) { QMessageBox::warning(this, QStringLiteral("New project"), err); return; }
            if (openFile(path)) m_home->hide();
        });
    }
    m_home->reload();
    m_home->setGeometry(0, menuBar()->height(), width(), height() - menuBar()->height());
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
        m_home->setGeometry(0, menuBar()->height(), width(), height() - menuBar()->height());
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
    for (QAction* top : menuBar()->actions())
        if (top->menu()) collect(top->menu(), top->text().remove('&'));
    for (auto& c : m_extraCommands) cmds.append(c);
    CommandPalette p(cmds, this);
    p.exec();
}

void MainWindow::setupMidi() {
    auto& midi = MidiInput::instance();
    const QString saved = QSettings().value("midi/input").toString();
    if (QSettings().value("midi/enabled", true).toBool()) {
        if (!midi.open(saved) && !saved.isEmpty()) midi.open(QString());
    }
    SettingsDialog::registerPage(QStringLiteral("MIDI"), [] {
        auto* page = new QWidget;
        auto* form = new QFormLayout(page);
        auto& midi = MidiInput::instance();
        auto* port = new QComboBox(page);
        port->addItem(QStringLiteral("None"));
        port->addItems(midi.ports());
        port->setCurrentText(midi.currentPort().isEmpty() ? QStringLiteral("None") : midi.currentPort());
        if (midi.ports().isEmpty()) port->setToolTip(QStringLiteral("No MIDI keyboard detected. Plug it in, then reopen Settings."));
        QObject::connect(port, &QComboBox::activated, page, [port](int i) {
            auto& midi = MidiInput::instance();
            if (i == 0) { midi.close(); QSettings().setValue("midi/enabled", false); return; }
            QSettings().setValue("midi/enabled", true);
            midi.open(port->currentText());
        });
        form->addRow(QStringLiteral("MIDI keyboard"), port);
        auto* rec = new QCheckBox(QStringLiteral("Record notes into the pattern while playing"), page);
        rec->setChecked(midi.recording());
        QObject::connect(rec, &QCheckBox::toggled, page, [](bool on) { MidiInput::instance().setRecording(on); });
        form->addRow(QString(), rec);
        auto* tip = new QLabel(QStringLiteral("The keyboard plays the selected instrument. Recorded notes snap to the "
                                              "16th grid and loop with the pattern."), page);
        tip->setWordWrap(true);
        tip->setProperty("dim", true);
        form->addRow(QString(), tip);
        return page;
    });
    connect(&midi, &MidiInput::portChanged, this, [](const QString& name) {
        emit App::get().statusMessage(QStringLiteral("MIDI keyboard connected: %1").arg(name));
    });
}

void MainWindow::showEvent(QShowEvent* e) {
    QMainWindow::showEvent(e);
    Theme::styleWindow(this);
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
    s.setValue("ui/docks", m_docks->saveState());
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

bool MainWindow::eventFilter(QObject* obj, QEvent* ev) {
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
    const int ch = a.selectedChannel();
    int base;
    {
        auto g = a.project().lock();
        base = (StepRow::defaultKey(ch) / 12) * 12;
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
        "<h3>Make a beat in 5 steps</h3>"
        "<ol>"
        "<li><b>Sequencer</b>: click the cells to place kick, clap and hi-hats. Right-click a hi-hat step to add a <i>roll</i> (x2, x3, x4…).</li>"
        "<li><b>Piano roll</b>: select the 808 or the Melody in the Sequencer, then draw notes. Enable <i>Snap to scale</i> to stay in key.</li>"
        "<li><b>Arrangement</b>: pick a pattern on the left and click in a track to place it. Switch to <b>Song</b> mode to hear everything.</li>"
        "<li><b>Mixer</b>: add EQ, compression, reverb… The master already has a limiter.</li>"
        "<li><b>File › Export</b>: WAV, MP3 and stems.</li>"
        "</ol>"
        "<h3>Shortcuts</h3>"
        "<table cellspacing=6>"
        "<tr><td><b>Space</b></td><td>Play / stop</td></tr>"
        "<tr><td><b>Ctrl+Z / Ctrl+Y</b></td><td>Undo / redo</td></tr>"
        "<tr><td><b>Ctrl+S</b></td><td>Save</td></tr>"
        "<tr><td><b>Ctrl+E</b></td><td>Export</td></tr>"
        "<tr><td><b>F5 / F6 / F7 / F9</b></td><td>Arrangement / Sequencer / Piano roll / Mixer</td></tr>"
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
