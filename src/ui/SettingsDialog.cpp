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

namespace halfstar {

static QList<QPair<QString, std::function<QWidget*()>>>& extraPages() {
    static QList<QPair<QString, std::function<QWidget*()>>> pages;
    return pages;
}

void SettingsDialog::registerPage(const QString& name, std::function<QWidget*()> factory) {
    extraPages().append({ name, std::move(factory) });
}

static QWidget* pageShell(const QString& title, const QString& subtitle, QLayout* content) {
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
    m_nav->setStyleSheet(QStringLiteral("QListWidget{background:%1;padding:12px 8px;border-right:1px solid %2;}")
                             .arg(Theme::c().panel.name(), Theme::c().border.name()));
    m_pages = new QStackedWidget(this);
    l->addWidget(m_nav);
    l->addWidget(m_pages, 1);
    addPage(QStringLiteral("General"), generalPage());
    addPage(QStringLiteral("Audio"), audioPage());
    addPage(QStringLiteral("Appearance"), appearancePage());
    addPage(QStringLiteral("Folders"), foldersPage());
    for (auto& [name, factory] : extraPages()) addPage(name, factory());
    connect(m_nav, &QListWidget::currentRowChanged, m_pages, &QStackedWidget::setCurrentIndex);
    m_nav->setCurrentRow(0);
}

void SettingsDialog::addPage(const QString& name, QWidget* page) {
    m_nav->addItem(name);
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
    auto* v = new QVBoxLayout;
    auto* seg = new QFrame;
    seg->setProperty("segmented", true);
    auto* sl = new QHBoxLayout(seg);
    sl->setContentsMargins(3, 3, 3, 3);
    sl->setSpacing(2);
    auto* grp = new QButtonGroup(seg);
    for (const QString& m : Theme::instance().modes()) {
        auto* b = new QToolButton(seg);
        b->setText(m);
        b->setCheckable(true);
        b->setChecked(m == Theme::instance().mode());
        b->setMinimumWidth(90);
        grp->addButton(b);
        sl->addWidget(b);
        connect(b, &QToolButton::clicked, this, [this, m] { Theme::instance().apply(m); Theme::styleWindow(this); });
    }
    auto* row = new QHBoxLayout;
    row->addWidget(seg);
    row->addStretch(1);
    v->addLayout(row);
    return pageShell(QStringLiteral("Appearance"), QStringLiteral("Dark is easier on the eyes in long sessions. System follows Windows."), v);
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
    return pageShell(QStringLiteral("Folders"), QStringLiteral("Where Halfstar Studio keeps your work."), f);
}

} // namespace halfstar
