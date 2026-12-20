#include "MainWindow.h"
#include "ArrangementPanel.h"
#include "BrowserPanel.h"
#include "ExportDialog.h"
#include "InspectorPanel.h"
#include "MixerPanel.h"
#include "PianoRollPanel.h"
#include "SequencerPanel.h"
#include "Theme.h"
#include "TransportBar.h"
#include "core/App.h"

#include <DockAreaWidget.h>
#include <DockManager.h>
#include <DockWidget.h>

#include <QAbstractSpinBox>
#include <QActionGroup>
#include <QApplication>
#include <QCloseEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenuBar>
#include <QMessageBox>
#include <QSettings>
#include <QShortcut>
#include <QStatusBar>
#include <QTextEdit>
#include <QToolBar>

namespace halfstar {

MainWindow::MainWindow() {
    setWindowIcon(QIcon(":/icons/halfstar.png"));
    resize(1500, 920);

    // Barre de transport fixe en haut
    auto* tb = new QToolBar(QStringLiteral("Transport"), this);
    tb->setMovable(false);
    tb->setFloatable(false);
    tb->addWidget(new TransportBar(tb));
    tb->setObjectName("transport");
    addToolBar(Qt::TopToolBarArea, tb);

    buildDocks();
    buildMenus();

    auto& a = App::get();
    connect(&a, &App::titleChanged, this, &MainWindow::updateTitle);
    connect(&a, &App::statusMessage, this, [this](const QString& m) { statusBar()->showMessage(m, 8000); });
    connect(&a.engine(), &AudioEngine::recordingFinished, this, [this] {
        statusBar()->showMessage(QStringLiteral("Prise de voix ajoutée dans l'Arrangement."), 6000);
    });
    statusBar()->showMessage(a.engine().isRunning()
        ? QStringLiteral("Prêt · Sortie audio : %1 · %2 Hz").arg(a.engine().deviceName()).arg(int(a.engine().sampleRate()))
        : QStringLiteral("Aucune sortie audio détectée : la lecture est désactivée, l'export fonctionne."));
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
    // Pas de fenêtres flottantes : tout reste rangé dans des onglets
    d->setFeature(ads::CDockWidget::DockWidgetFloatable, false);
    // Pas de croix non plus : un débutant ne peut pas « perdre » un panneau (menu Affichage pour y revenir)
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
    m_docks->setStyleSheet(QString()); // le thème global s'applique

    auto* browser = addPanel(new BrowserPanel, QStringLiteral("Navigateur"), "browser");
    auto* arrangement = addPanel(new ArrangementPanel, QStringLiteral("Arrangement"), "arrangement");
    auto* pianoRoll = addPanel(new PianoRollPanel, QStringLiteral("Piano roll"), "pianoroll");
    auto* sequencer = addPanel(new SequencerPanel, QStringLiteral("Séquenceur"), "sequencer");
    auto* mixer = addPanel(new MixerPanel, QStringLiteral("Table de mixage"), "mixer");
    auto* inspector = addPanel(new InspectorPanel, QStringLiteral("Instrument"), "inspector");

    // Disposition : navigateur à gauche, arrangement/piano roll au centre,
    // séquenceur/mixage en bas, réglages d'instrument à droite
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

    // Sélectionner un instrument ouvre son piano roll si on double-clique (via raccourci F7)
    connect(&App::get(), &App::channelSelected, this, [inspector] { inspector->toggleView(true); });
}

void MainWindow::resetLayout() { m_docks->restoreState(m_defaultState); for (auto* d : m_panels) d->toggleView(true); }

void MainWindow::buildMenus() {
    auto& a = App::get();
    auto* file = menuBar()->addMenu(QStringLiteral("&Fichier"));
    file->addAction(QStringLiteral("Nouvelle prod (modèle)"), QKeySequence::New, this, [this] {
        if (maybeSave()) App::get().newProject(true);
    });
    file->addAction(QStringLiteral("Projet vide"), this, [this] { if (maybeSave()) App::get().newProject(false); });
    file->addAction(QStringLiteral("Ouvrir…"), QKeySequence::Open, this, [this] {
        if (!maybeSave()) return;
        QString f = QFileDialog::getOpenFileName(this, QStringLiteral("Ouvrir un projet"), App::projectsDir(),
                                                 QStringLiteral("Projets Halfstar Studio (*.hstudio)"));
        if (!f.isEmpty()) openFile(f);
    });
    file->addSeparator();
    file->addAction(QStringLiteral("Enregistrer"), QKeySequence::Save, this, [this] { save(false); });
    file->addAction(QStringLiteral("Enregistrer sous…"), QKeySequence::SaveAs, this, [this] { save(true); });
    file->addSeparator();
    file->addAction(QStringLiteral("Exporter (WAV / MP3 / pistes)…"), QKeySequence(Qt::CTRL | Qt::Key_E), this, [this] {
        ExportDialog d(this);
        d.exec();
    });
    file->addSeparator();
    file->addAction(QStringLiteral("Quitter"), QKeySequence::Quit, this, &QWidget::close);

    auto* edit = menuBar()->addMenu(QStringLiteral("&Édition"));
    auto* undo = edit->addAction(QStringLiteral("Annuler"), QKeySequence::Undo, &a, &App::undo);
    auto* redo = edit->addAction(QStringLiteral("Rétablir"), QKeySequence(Qt::CTRL | Qt::Key_Y), &a, &App::redo);
    auto upd = [undo, redo] { undo->setEnabled(App::get().canUndo()); redo->setEnabled(App::get().canRedo()); };
    connect(&a, &App::historyChanged, this, upd);
    upd();

    auto* view = menuBar()->addMenu(QStringLiteral("&Affichage"));
    const QKeySequence keys[] = { Qt::Key_F8, Qt::Key_F5, Qt::Key_F7, Qt::Key_F6, Qt::Key_F9, Qt::Key_F10 };
    for (int i = 0; i < m_panels.size(); ++i) {
        auto* d = m_panels[i];
        QAction* act = view->addAction(d->windowTitle());
        act->setShortcut(keys[i]);
        connect(act, &QAction::triggered, this, [d] { d->toggleView(true); d->setAsCurrentTab(); d->raise(); });
    }
    view->addSeparator();
    view->addAction(QStringLiteral("Réinitialiser la disposition"), this, &MainWindow::resetLayout);
    auto* themes = view->addMenu(QStringLiteral("Thème"));
    auto* grp = new QActionGroup(this);
    for (const QString& n : Theme::instance().names()) {
        QAction* act = themes->addAction(n);
        act->setCheckable(true);
        act->setChecked(n == Theme::instance().current());
        grp->addAction(act);
        connect(act, &QAction::triggered, this, [n] { Theme::instance().apply(n); });
    }

    auto* help = menuBar()->addMenu(QStringLiteral("Ai&de"));
    help->addAction(QStringLiteral("Raccourcis et premiers pas"), QKeySequence(Qt::Key_F1), this, &MainWindow::showShortcuts);
    help->addAction(QStringLiteral("À propos de Halfstar Studio"), this, &MainWindow::showAbout);

    // Espace : lecture / stop (sauf pendant la saisie de texte)
    auto* space = new QShortcut(QKeySequence(Qt::Key_Space), this);
    space->setContext(Qt::ApplicationShortcut);
    connect(space, &QShortcut::activated, this, [] { App::get().engine().togglePlay(); });
}

void MainWindow::updateTitle() {
    auto& a = App::get();
    QString t;
    { auto g = a.project().lock(); t = a.project().title; }
    setWindowTitle(QStringLiteral("%1%2 — Halfstar Studio").arg(t, a.isModified() ? QStringLiteral(" •") : QString()));
}

bool MainWindow::openFile(const QString& path) {
    QString err;
    if (!App::get().openProject(path, &err)) {
        QMessageBox::warning(this, QStringLiteral("Ouvrir"), QStringLiteral("Impossible d'ouvrir le projet :\n%1").arg(err));
        return false;
    }
    statusBar()->showMessage(QStringLiteral("Projet ouvert : %1").arg(QFileInfo(path).fileName()), 5000);
    return true;
}

bool MainWindow::save(bool saveAs) {
    auto& a = App::get();
    QString path = a.projectPath();
    if (saveAs || path.isEmpty()) {
        QString title;
        { auto g = a.project().lock(); title = a.project().title; }
        path = QFileDialog::getSaveFileName(this, QStringLiteral("Enregistrer le projet"),
                                            App::projectsDir() + "/" + title + ".hstudio",
                                            QStringLiteral("Projets Halfstar Studio (*.hstudio)"));
        if (path.isEmpty()) return false;
        if (!path.endsWith(".hstudio")) path += ".hstudio";
    }
    QString err;
    if (!a.saveProject(path, &err)) {
        QMessageBox::warning(this, QStringLiteral("Enregistrer"), err);
        return false;
    }
    statusBar()->showMessage(QStringLiteral("Projet enregistré."), 4000);
    return true;
}

bool MainWindow::maybeSave() {
    if (!App::get().isModified()) return true;
    auto r = QMessageBox::question(this, QStringLiteral("Halfstar Studio"),
                                   QStringLiteral("La prod a été modifiée. Enregistrer avant de continuer ?"),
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

// Jouer avec le clavier de l'ordinateur (disposition AZERTY)
static int keyToSemitone(int key) {
    switch (key) {
    // rangée du bas : W S X D C V G B H N J ,  -> Do à Si
    case Qt::Key_W: return 0;  case Qt::Key_S: return 1;  case Qt::Key_X: return 2;  case Qt::Key_D: return 3;
    case Qt::Key_C: return 4;  case Qt::Key_V: return 5;  case Qt::Key_G: return 6;  case Qt::Key_B: return 7;
    case Qt::Key_H: return 8;  case Qt::Key_N: return 9;  case Qt::Key_J: return 10; case Qt::Key_Comma: return 11;
    // rangée du haut : A Z E R T Y U I O P -> octave supérieure (touches blanches)
    case Qt::Key_A: return 12; case Qt::Key_Z: return 14; case Qt::Key_E: return 16; case Qt::Key_R: return 17;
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
    const int semi = keyToSemitone(ke->key());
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
    box.setWindowTitle(QStringLiteral("Premiers pas"));
    box.setTextFormat(Qt::RichText);
    box.setText(QStringLiteral(
        "<h3>Faire une prod en 5 étapes</h3>"
        "<ol>"
        "<li><b>Séquenceur</b> : clique sur les cases pour placer kick, clap, hi-hats. Clic droit sur un hi-hat = <i>roll</i> (x2, x3, x4…).</li>"
        "<li><b>Piano roll</b> : choisis la 808 ou la Mélodie dans le Séquenceur, puis dessine tes notes. Coche « Rester dans la gamme » pour ne jamais faire de fausse note.</li>"
        "<li><b>Arrangement</b> : choisis un pattern à gauche puis clique dans une piste pour le poser. Passe en mode <b>Morceau</b> pour tout écouter.</li>"
        "<li><b>Table de mixage</b> : ajoute EQ, compresseur, réverb… Le Master a déjà un limiteur.</li>"
        "<li><b>Fichier › Exporter</b> : WAV, MP3 et pistes séparées pour le rappeur.</li>"
        "</ol>"
        "<h3>Raccourcis</h3>"
        "<table cellspacing=6>"
        "<tr><td><b>Espace</b></td><td>Lecture / stop</td></tr>"
        "<tr><td><b>Ctrl+Z / Ctrl+Y</b></td><td>Annuler / rétablir</td></tr>"
        "<tr><td><b>Ctrl+S</b></td><td>Enregistrer</td></tr>"
        "<tr><td><b>Ctrl+E</b></td><td>Exporter</td></tr>"
        "<tr><td><b>F5 / F6 / F7 / F9</b></td><td>Arrangement / Séquenceur / Piano roll / Mixage</td></tr>"
        "<tr><td><b>W S X D C V…</b></td><td>Jouer l'instrument sélectionné au clavier (AZERTY)</td></tr>"
        "<tr><td><b>A Z E R T Y U</b></td><td>Octave du dessus</td></tr>"
        "</table>"));
    box.exec();
}

void MainWindow::showAbout() {
    QMessageBox::about(this, QStringLiteral("Halfstar Studio"),
        QStringLiteral("<h2>Halfstar Studio %1</h2>"
                       "<p>Station de production musicale libre et gratuite, pensée pour le rap français.</p>"
                       "<p>Logiciel open source sous licence Apache 2.0.<br>"
                       "Construit avec Qt, Qt Advanced Docking System, miniaudio, Signalsmith Stretch, LAME et le SDK VST3.</p>")
            .arg(QStringLiteral(HALFSTAR_VERSION)));
}

} // namespace halfstar
