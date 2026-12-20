#include "ExportDialog.h"
#include "core/App.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QRegularExpression>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QProgressDialog>
#include <QPushButton>
#include <QSettings>
#include <QUrl>

namespace halfstar {

ExportDialog::ExportDialog(QWidget* parent) : QDialog(parent) {
    setWindowTitle(QStringLiteral("Exporter la prod"));
    setMinimumWidth(520);
    auto& a = App::get();
    auto* form = new QFormLayout(this);
    form->setSpacing(10);

    auto* folderRow = new QHBoxLayout;
    m_folder = new QLineEdit(QSettings().value("export/folder", App::userDir() + "/Exports").toString(), this);
    auto* browse = new QPushButton(QStringLiteral("…"), this);
    folderRow->addWidget(m_folder, 1);
    folderRow->addWidget(browse);
    form->addRow(QStringLiteral("Dossier"), folderRow);
    QString title;
    { auto g = a.project().lock(); title = a.project().title; }
    m_name = new QLineEdit(title, this);
    form->addRow(QStringLiteral("Nom"), m_name);

    m_wav = new QCheckBox(QStringLiteral("WAV (qualité studio)"), this);
    m_wav->setChecked(true);
    m_bits = new QComboBox(this);
    m_bits->addItem(QStringLiteral("24 bits"), 24);
    m_bits->addItem(QStringLiteral("16 bits"), 16);
    m_bits->addItem(QStringLiteral("32 bits flottant"), 32);
    auto* wavRow = new QHBoxLayout;
    wavRow->addWidget(m_wav);
    wavRow->addWidget(m_bits);
    wavRow->addStretch(1);
    form->addRow(QString(), wavRow);

    m_mp3 = new QCheckBox(QStringLiteral("MP3 (pour envoyer au rappeur)"), this);
    m_mp3->setChecked(true);
    m_kbps = new QComboBox(this);
    m_kbps->addItem(QStringLiteral("320 kb/s"), 320);
    m_kbps->addItem(QStringLiteral("256 kb/s"), 256);
    m_kbps->addItem(QStringLiteral("192 kb/s"), 192);
    auto* mp3Row = new QHBoxLayout;
    mp3Row->addWidget(m_mp3);
    mp3Row->addWidget(m_kbps);
    mp3Row->addStretch(1);
    form->addRow(QString(), mp3Row);
#ifndef HALFSTAR_HAS_MP3
    m_mp3->setChecked(false);
    m_mp3->setEnabled(false);
    m_kbps->setEnabled(false);
#endif

    m_stems = new QCheckBox(QStringLiteral("Pistes séparées (stems) — une piste WAV par piste de mixage"), this);
    form->addRow(QString(), m_stems);

    bool song;
    { auto g = a.project().lock(); song = a.project().songMode && !a.project().clips.empty(); }
    auto* info = new QLabel(song ? QStringLiteral("Tout l'arrangement sera exporté, avec 2 secondes de fin pour les queues de réverb.")
                                 : QStringLiteral("Mode Pattern : seul le pattern courant sera exporté. Passe en mode « Morceau » pour exporter l'arrangement."), this);
    info->setWordWrap(true);
    info->setProperty("dim", true);
    form->addRow(info);

    auto* buttons = new QDialogButtonBox(this);
    auto* ok = buttons->addButton(QStringLiteral("Exporter"), QDialogButtonBox::AcceptRole);
    buttons->addButton(QStringLiteral("Annuler"), QDialogButtonBox::RejectRole);
    ok->setDefault(true);
    form->addRow(buttons);

    connect(browse, &QPushButton::clicked, this, [this] {
        QString d = QFileDialog::getExistingDirectory(this, QStringLiteral("Dossier d'export"), m_folder->text());
        if (!d.isEmpty()) m_folder->setText(d);
    });
    connect(buttons, &QDialogButtonBox::accepted, this, &ExportDialog::run);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
}

void ExportDialog::run() {
    if (!m_wav->isChecked() && !m_mp3->isChecked() && !m_stems->isChecked()) {
        QMessageBox::information(this, windowTitle(), QStringLiteral("Coche au moins un format."));
        return;
    }
    QString name = m_name->text().trimmed();
    if (name.isEmpty()) name = QStringLiteral("Prod");
    name.replace(QRegularExpression(QStringLiteral("[\\\\/:*?\"<>|]")), "_");
    const QString dir = m_folder->text();
    QDir().mkpath(dir);
    QSettings().setValue("export/folder", dir);

    AudioEngine::ExportOptions opt;
    if (m_wav->isChecked()) opt.wavPath = QDir(dir).filePath(name + ".wav");
    if (m_mp3->isChecked()) opt.mp3Path = QDir(dir).filePath(name + ".mp3");
    if (m_stems->isChecked()) opt.stemsDir = QDir(dir).filePath(name + QStringLiteral(" - pistes"));
    opt.bits = m_bits->currentData().toInt();
    opt.mp3Kbps = m_kbps->currentData().toInt();

    QProgressDialog prog(QStringLiteral("Export en cours…"), QStringLiteral("Annuler"), 0, 1000, this);
    prog.setWindowModality(Qt::WindowModal);
    prog.setMinimumDuration(0);
    QString err;
    bool ok = App::get().engine().exportSong(opt, [&](double f) {
        prog.setValue(int(f * 1000));
        QCoreApplication::processEvents();
        return !prog.wasCanceled();
    }, &err);
    prog.close();
    if (!ok) {
        QMessageBox::warning(this, windowTitle(), err.isEmpty() ? QStringLiteral("L'export a échoué.") : err);
        return;
    }
    accept();
    if (QMessageBox::question(parentWidget(), windowTitle(), QStringLiteral("Export terminé ! Ouvrir le dossier ?")) == QMessageBox::Yes)
        QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
}

} // namespace halfstar
