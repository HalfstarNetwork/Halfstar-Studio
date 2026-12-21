#include "SettingsDialog.h"
#include "Theme.h"
#include "core/App.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QStackedWidget>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>
#include <QProcess>
#include <QCoreApplication>
#include <QApplication>
#include <cmath>

namespace halfstar {

static QList<QPair<QString, std::function<QWidget*()>>>& extraPages() {
    static QList<QPair<QString, std::function<QWidget*()>>> pages;
    return pages;
}

void SettingsDialog::registerPage(const QString& name, std::function<QWidget*()> factory) {
    extraPages().append({ name, std::move(factory) });
}

static QWidget* pageShell(const QString& title, const QString& subtitle, QLayout* content) {
    // macOS-style forms: pop-up buttons keep their natural width
    if (auto* form = qobject_cast<QFormLayout*>(content)) {
        form->setFieldGrowthPolicy(QFormLayout::FieldsStayAtSizeHint);
        form->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);
        form->setHorizontalSpacing(14);
    }
    auto* w = new QWidget;
    auto* l = new QVBoxLayout(w);
    l->setContentsMargins(24, 20, 24, 20);
    l->setSpacing(6);
    auto* t = new QLabel(title, w);
    t->setFont(Theme::uiFont(15, QFont::DemiBold));
    l->addWidget(t);
    auto* s = new QLabel(subtitle, w);
    s->setProperty("dim", true);
    s->setWordWrap(true);
    l->addWidget(s);
    l->addSpacing(14);
    l->addLayout(content);
    l->addStretch(1);
    return w;
}

SettingsDialog::SettingsDialog(QWidget* parent) : QDialog(parent) {
    setWindowTitle(QStringLiteral("Settings"));
    resize(760, 500);
    auto* l = new QHBoxLayout(this);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(0);
    m_nav = new QListWidget(this);
    m_nav->setFixedWidth(190);
    m_nav->setStyleSheet(QStringLiteral("QListWidget{background:%1;padding:12px 8px;border-right:1px solid %2;}"
                                        "QListWidget::item{border-radius:6px;padding-left:8px;}")
                             .arg(Theme::c().window.name(), Theme::c().border.name()));
    m_pages = new QStackedWidget(this);
    l->addWidget(m_nav);
    l->addWidget(m_pages, 1);
    addPage(QStringLiteral("General"), generalPage());
    addPage(QStringLiteral("Audio"), audioPage());
    addPage(QStringLiteral("Appearance"), appearancePage());
    addPage(QStringLiteral("Editing"), editingPage());
    addPage(QStringLiteral("Folders"), foldersPage());
    for (auto& [name, factory] : extraPages()) addPage(name, factory());
    connect(m_nav, &QListWidget::currentRowChanged, m_pages, &QStackedWidget::setCurrentIndex);
    m_nav->setCurrentRow(0);
}

void SettingsDialog::showPage(int index) { m_nav->setCurrentRow(index); }

void SettingsDialog::addPage(const QString& name, QWidget* page) {
    m_nav->addItem(name);
    m_nav->item(m_nav->count() - 1)->setSizeHint(QSize(0, 30));
    m_pages->addWidget(page);
}

QWidget* SettingsDialog::generalPage() {
    QSettings s;
    auto* f = new QFormLayout;
    f->setSpacing(12);
    auto* sponsor = new QCheckBox(QStringLiteral("Show the \"Buy me a coffee\" message at startup"));
    sponsor->setChecked(s.value("ui/showSponsor", true).toBool());
    connect(sponsor, &QCheckBox::toggled, this, [](bool on) { QSettings().setValue("ui/showSponsor", on); });
    f->addRow(sponsor);
    auto* home = new QCheckBox(QStringLiteral("Show the project browser at startup"));
    home->setChecked(s.value("ui/showHome", true).toBool());
    connect(home, &QCheckBox::toggled, this, [](bool on) { QSettings().setValue("ui/showHome", on); });
    f->addRow(home);
    auto* reopen = new QCheckBox(QStringLiteral("Reopen the last project at startup"));
    reopen->setChecked(s.value("ui/reopenLast", false).toBool());
    connect(reopen, &QCheckBox::toggled, this, [](bool on) { QSettings().setValue("ui/reopenLast", on); });
    f->addRow(reopen);
    auto* splash = new QCheckBox(QStringLiteral("Show the splash screen while loading"));
    splash->setChecked(s.value("ui/showSplash", true).toBool());
    connect(splash, &QCheckBox::toggled, this, [](bool on) { QSettings().setValue("ui/showSplash", on); });
    f->addRow(splash);
    auto* autosave = new QSpinBox;
    autosave->setRange(0, 30);
    autosave->setSuffix(QStringLiteral(" min"));
    autosave->setSpecialValueText(QStringLiteral("Off"));
    autosave->setValue(s.value("project/autosaveMinutes", 2).toInt());
    connect(autosave, &QSpinBox::valueChanged, this, [](int v) { QSettings().setValue("project/autosaveMinutes", v); });
    f->addRow(QStringLiteral("Autosave every"), autosave);
    auto* versions = new QSpinBox;
    versions->setRange(1, 200);
    versions->setValue(s.value("project/maxVersions", 30).toInt());
    connect(versions, &QSpinBox::valueChanged, this, [](int v) { QSettings().setValue("project/maxVersions", v); });
    f->addRow(QStringLiteral("Versions kept per project"), versions);
    auto* tour = new QPushButton(QStringLiteral("Show the guided tour again"));
    connect(tour, &QPushButton::clicked, this, [this] { QSettings().setValue("ui/tourDone", false); emit App::get().statusMessage(QStringLiteral("The guided tour will start next time Halfstar Studio opens.")); });
    f->addRow(tour);
    auto* sponsorBtn = new QPushButton(QStringLiteral("Support the project on GitHub Sponsors"));
    sponsorBtn->setProperty("primary", true);
    connect(sponsorBtn, &QPushButton::clicked, this, [] { QDesktopServices::openUrl(QUrl(QStringLiteral("https://github.com/sponsors/oscar-soirey"))); });
    f->addRow(sponsorBtn);
    return pageShell(QStringLiteral("General"), QStringLiteral("Startup, autosave and help."), f);
}

QWidget* SettingsDialog::audioPage() {
    QSettings s;
    auto& eng = App::get().engine();
    auto* f = new QFormLayout;
    f->setSpacing(12);
    auto* device = new QComboBox;
    device->addItem(QStringLiteral("System default"), QString());
    for (const QString& d : AudioEngine::outputDevices()) device->addItem(d, d);
    device->setCurrentIndex(std::max(0, device->findData(s.value("audio/device").toString())));
    f->addRow(QStringLiteral("Output device"), device);
    auto* buffer = new QComboBox;
    for (int b : { 64, 128, 256, 512, 1024, 2048 }) buffer->addItem(QStringLiteral("%1 samples").arg(b), b);
    buffer->setCurrentIndex(std::max(0, buffer->findData(s.value("audio/buffer", 256).toInt())));
    f->addRow(QStringLiteral("Buffer size"), buffer);
    auto* rate = new QComboBox;
    for (int r : { 44100, 48000, 96000 }) rate->addItem(QStringLiteral("%1 Hz").arg(r), r);
    rate->setCurrentIndex(std::max(0, rate->findData(s.value("audio/rate", 48000).toInt())));
    f->addRow(QStringLiteral("Sample rate"), rate);
    auto* status = new QLabel;
    status->setProperty("dim", true);
    auto refresh = [status, &eng] {
        status->setText(eng.isRunning()
            ? QStringLiteral("Running on %1 · %2 Hz · %3 ms latency").arg(eng.deviceName()).arg(int(eng.sampleRate())).arg(eng.latencyMs(), 0, 'f', 1)
            : QStringLiteral("No audio output is running."));
    };
    refresh();
    auto* apply = new QPushButton(QStringLiteral("Apply"));
    apply->setProperty("primary", true);
    connect(apply, &QPushButton::clicked, this, [device, buffer, rate, refresh, this] {
        QSettings s;
        s.setValue("audio/device", device->currentData());
        s.setValue("audio/buffer", buffer->currentData());
        s.setValue("audio/rate", rate->currentData());
        QString err;
        if (!App::get().engine().restart(&err)) QMessageBox::warning(this, QStringLiteral("Audio"), err);
        refresh();
    });
    f->addRow(status);
    f->addRow(apply);
    auto* tip = new QLabel(QStringLiteral("Lower buffer = less delay when playing live, but more risk of crackles. 256 is a good start."));
    tip->setProperty("hint", true);
    tip->setWordWrap(true);
    f->addRow(tip);
    return pageShell(QStringLiteral("Audio"), QStringLiteral("Where the sound goes and how fast it responds."), f);
}

QWidget* SettingsDialog::appearancePage() {
    auto* f = new QFormLayout;
    f->setSpacing(14);
    QSettings st;

    // Theme
    auto* seg = new QFrame;
    seg->setProperty("segmented", true);
    auto* sl = new QHBoxLayout(seg);
    sl->setContentsMargins(2, 2, 2, 2);
    sl->setSpacing(2);
    auto* grp = new QButtonGroup(seg);
    for (const QString& m : Theme::instance().modes()) {
        auto* b = new QToolButton(seg);
        b->setText(m == QStringLiteral("System") ? QStringLiteral("Auto") : m);
        b->setCheckable(true);
        b->setChecked(m == Theme::instance().mode());
        b->setMinimumWidth(80);
        grp->addButton(b);
        sl->addWidget(b);
        connect(b, &QToolButton::clicked, this, [this, m] { Theme::instance().apply(m); Theme::styleWindow(this); });
    }
    auto* themeRow = new QHBoxLayout;
    themeRow->addWidget(seg);
    themeRow->addStretch(1);
    f->addRow(QStringLiteral("Appearance"), themeRow);

    // Accent colour: round swatches like macOS
    auto* accents = new QHBoxLayout;
    accents->setSpacing(8);
    auto* accentName = new QLabel(Theme::instance().accent());
    accentName->setProperty("dim", true);
    auto* accentGroup = new QButtonGroup(this);
    for (const QString& name : Theme::accents()) {
        auto* b = new QToolButton;
        b->setCheckable(true);
        b->setChecked(name == Theme::instance().accent());
        b->setFixedSize(22, 22);
        b->setToolTip(name);
        const QColor col = Theme::accentColor(name, Theme::c().dark);
        b->setStyleSheet(QStringLiteral("QToolButton{background:%1;border-radius:11px;border:2px solid %1;min-height:0;padding:0;}"
                                        "QToolButton:checked{border:2px solid %2;}")
                             .arg(col.name(), Theme::c().text.name()));
        accentGroup->addButton(b);
        accents->addWidget(b);
        connect(b, &QToolButton::clicked, this, [this, name, accentName] {
            Theme::instance().setAccent(name);
            accentName->setText(name);
            Theme::styleWindow(this);
        });
    }
    accents->addSpacing(6);
    accents->addWidget(accentName);
    accents->addStretch(1);
    f->addRow(QStringLiteral("Accent colour"), accents);

    // Font and text size
    auto* font = new QComboBox;
    font->addItem(QStringLiteral("Inter (recommended)"), QStringLiteral("Inter"));
    font->addItem(QStringLiteral("System font"), QStringLiteral("System"));
    font->setCurrentIndex(std::max(0, font->findData(st.value("ui/font", QStringLiteral("Inter")))));
    auto* size = new QComboBox;
    const QList<QPair<QString, double>> sizes = { { QStringLiteral("Small"), 8.75 }, { QStringLiteral("Default"), 9.5 },
                                                   { QStringLiteral("Large"), 10.5 }, { QStringLiteral("Extra large"), 11.5 } };
    for (auto& [n, v] : sizes) size->addItem(n, v);
    const double cur = Theme::baseFontSize();
    int best = 1;
    for (int i = 0; i < size->count(); ++i) if (std::abs(size->itemData(i).toDouble() - cur) < 0.1) best = i;
    size->setCurrentIndex(best);
    auto applyFont = [font, size] { Theme::instance().setFont(font->currentData().toString(), size->currentData().toDouble()); };
    connect(font, &QComboBox::activated, this, applyFont);
    connect(size, &QComboBox::activated, this, applyFont);
    f->addRow(QStringLiteral("Font"), font);
    f->addRow(QStringLiteral("Text size"), size);

    // Interface scale (restart)
    auto* scale = new QComboBox;
    for (int pct : { 80, 90, 100, 110, 125, 150, 175, 200 }) scale->addItem(QStringLiteral("%1 %").arg(pct), pct / 100.0);
    const double curScale = st.value("ui/scale", 1.0).toDouble();
    int si = 2;
    for (int i = 0; i < scale->count(); ++i) if (std::abs(scale->itemData(i).toDouble() - curScale) < 0.01) si = i;
    scale->setCurrentIndex(si);
    auto* restart = new QPushButton(QStringLiteral("Restart now"));
    restart->setVisible(false);
    connect(scale, &QComboBox::activated, this, [scale, restart] {
        QSettings().setValue("ui/scale", scale->currentData().toDouble());
        restart->setVisible(true);
    });
    connect(restart, &QPushButton::clicked, this, [this] {
        if (auto* w = parentWidget() ? parentWidget()->window() : nullptr) {
            if (!w->close()) return;        // the main window asks to save first
        }
        QProcess::startDetached(QCoreApplication::applicationFilePath(), {});
        qApp->quit();
    });
    auto* scaleRow = new QHBoxLayout;
    scaleRow->addWidget(scale);
    scaleRow->addWidget(restart);
    scaleRow->addStretch(1);
    f->addRow(QStringLiteral("Interface scale"), scaleRow);
    auto* scaleHint = new QLabel(QStringLiteral("Makes every panel, button and text bigger or smaller. Applied after a restart."));
    scaleHint->setProperty("dim", true);
    scaleHint->setWordWrap(true);
    f->addRow(QString(), scaleHint);
    return pageShell(QStringLiteral("Appearance"), QStringLiteral("Light or dark, accent colour, font and size of the interface."), f);
}

QWidget* SettingsDialog::editingPage() {
    QSettings s;
    auto* f = new QFormLayout;
    f->setSpacing(12);
    auto check = [this, f, &s](const QString& text, const QString& key, bool def) {
        auto* c = new QCheckBox(text);
        c->setChecked(s.value(key, def).toBool());
        connect(c, &QCheckBox::toggled, this, [key](bool on) { QSettings().setValue(key, on); });
        f->addRow(c);
    };
    check(QStringLiteral("Play sounds when clicking them in the Browser"), QStringLiteral("browser/preview"), true);
    check(QStringLiteral("Play notes while drawing in the Piano roll"), QStringLiteral("pianoroll/audition"), true);
    auto* snap = new QComboBox;
    snap->addItems({ QStringLiteral("1/4 (beat)"), QStringLiteral("1/8"), QStringLiteral("1/16 (step)"), QStringLiteral("1/32"),
                     QStringLiteral("1/8 triplet"), QStringLiteral("1/16 triplet"), QStringLiteral("1/32 triplet"), QStringLiteral("Off") });
    snap->setCurrentIndex(std::clamp(s.value("pianoroll/snap", 2).toInt(), 0, snap->count() - 1));
    connect(snap, &QComboBox::activated, this, [](int i) { QSettings().setValue("pianoroll/snap", i); });
    f->addRow(QStringLiteral("Piano roll grid"), snap);
    return pageShell(QStringLiteral("Editing"), QStringLiteral("How the editors behave while you work."), f);
}

QWidget* SettingsDialog::foldersPage() {
    auto* f = new QFormLayout;
    f->setSpacing(12);
    auto folderRow = [this, f](const QString& label, const QString& key, const QString& def) {
        auto* row = new QHBoxLayout;
        auto* edit = new QLineEdit(QSettings().value(key, def).toString());
        edit->setReadOnly(true);
        auto* pick = new QPushButton(QStringLiteral("Change…"));
        auto* open = new QPushButton(QStringLiteral("Open"));
        open->setProperty("flat", true);
        row->addWidget(edit, 1);
        row->addWidget(pick);
        row->addWidget(open);
        f->addRow(label, row);
        connect(pick, &QPushButton::clicked, this, [this, edit, key] {
            QString d = QFileDialog::getExistingDirectory(this, QString(), edit->text());
            if (d.isEmpty()) return;
            QSettings().setValue(key, d);
            edit->setText(d);
        });
        connect(open, &QPushButton::clicked, this, [edit] { QDesktopServices::openUrl(QUrl::fromLocalFile(edit->text())); });
    };
    folderRow(QStringLiteral("Projects"), QStringLiteral("folders/projects"), App::projectsDir());
    folderRow(QStringLiteral("Exports"), QStringLiteral("export/folder"), App::userDir() + "/Exports");
    folderRow(QStringLiteral("Recordings"), QStringLiteral("folders/recordings"), App::get().engine().recordingsDir());
    QWidget* page = pageShell(QStringLiteral("Folders"), QStringLiteral("Where Halfstar Studio keeps your work."), f);
    f->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);   // the paths use the full width
    return page;
}

} // namespace halfstar
