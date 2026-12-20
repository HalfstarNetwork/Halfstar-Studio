#include "ExportDialog.h"
#include "core/App.h"
#include "core/Extensions.h"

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
    setWindowTitle(QStringLiteral("Export"));
    setMinimumWidth(520);
    auto& a = App::get();
    auto* form = new QFormLayout(this);
    form->setSpacing(10);

    auto* folderRow = new QHBoxLayout;
    m_folder = new QLineEdit(QSettings().value("export/folder", App::userDir() + "/Exports").toString(), this);
    auto* browse = new QPushButton(QStringLiteral("…"), this);
    folderRow->addWidget(m_folder, 1);
    folderRow->addWidget(browse);
    form->addRow(QStringLiteral("Folder"), folderRow);
    QString title;
    { auto g = a.project().lock(); title = a.project().title; }
    m_name = new QLineEdit(title, this);
    form->addRow(QStringLiteral("Name"), m_name);

    m_wav = new QCheckBox(QStringLiteral("WAV (studio quality)"), this);
    m_wav->setChecked(true);
    m_bits = new QComboBox(this);
    m_bits->addItem(QStringLiteral("24-bit"), 24);
    m_bits->addItem(QStringLiteral("16-bit"), 16);
    m_bits->addItem(QStringLiteral("32-bit float"), 32);
    auto* wavRow = new QHBoxLayout;
    wavRow->addWidget(m_wav);
    wavRow->addWidget(m_bits);
    wavRow->addStretch(1);
    form->addRow(QString(), wavRow);

    m_mp3 = new QCheckBox(QStringLiteral("MP3 (to share)"), this);
    m_mp3->setChecked(true);
    m_kbps = new QComboBox(this);
    m_kbps->addItem(QStringLiteral("320 kbps"), 320);
    m_kbps->addItem(QStringLiteral("256 kbps"), 256);
    m_kbps->addItem(QStringLiteral("192 kbps"), 192);
    auto* mp3Row = new QHBoxLayout;
    mp3Row->addWidget(m_mp3);
    mp3Row->addWidget(m_kbps);
    mp3Row->addStretch(1);
    form->addRow(QString(), mp3Row);
    if (!Extensions::get().encoder(QStringLiteral("mp3"))) {
        m_mp3->setChecked(false);
        m_mp3->setEnabled(false);
        m_kbps->setEnabled(false);
        m_mp3->setToolTip(QStringLiteral("Turn on the \"MP3 Export\" plugin in Tools › Plugins to export MP3 files."));
    }

    m_stems = new QCheckBox(QStringLiteral("Stems — one WAV file per mixer track"), this);
    form->addRow(QString(), m_stems);

    bool song;
    { auto g = a.project().lock(); song = a.project().songMode && !a.project().clips.empty(); }
    auto* info = new QLabel(song ? QStringLiteral("The whole arrangement will be exported, plus 2 seconds for reverb tails.")
                                 : QStringLiteral("Pattern mode: only the current pattern will be exported. Switch to Song mode to export the arrangement."), this);
    info->setWordWrap(true);
    info->setProperty("dim", true);
    form->addRow(info);

    auto* buttons = new QDialogButtonBox(this);
    auto* ok = buttons->addButton(QStringLiteral("Export"), QDialogButtonBox::AcceptRole);
    buttons->addButton(QStringLiteral("Cancel"), QDialogButtonBox::RejectRole);
    ok->setDefault(true);
    form->addRow(buttons);

    connect(browse, &QPushButton::clicked, this, [this] {
        QString d = QFileDialog::getExistingDirectory(this, QStringLiteral("Export folder"), m_folder->text());
        if (!d.isEmpty()) m_folder->setText(d);
    });
    connect(buttons, &QDialogButtonBox::accepted, this, &ExportDialog::run);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
}

void ExportDialog::run() {
    if (!m_wav->isChecked() && !m_mp3->isChecked() && !m_stems->isChecked()) {
        QMessageBox::information(this, windowTitle(), QStringLiteral("Select at least one format."));
        return;
    }
    QString name = m_name->text().trimmed();
    if (name.isEmpty()) name = QStringLiteral("Beat");
    name.replace(QRegularExpression(QStringLiteral("[\\\\/:*?\"<>|]")), "_");
    const QString dir = m_folder->text();
    QDir().mkpath(dir);
    QSettings().setValue("export/folder", dir);

    AudioEngine::ExportOptions opt;
    if (m_wav->isChecked()) opt.wavPath = QDir(dir).filePath(name + ".wav");
    if (m_mp3->isChecked()) opt.mp3Path = QDir(dir).filePath(name + ".mp3");
    if (m_stems->isChecked()) opt.stemsDir = QDir(dir).filePath(name + QStringLiteral(" - stems"));
    opt.bits = m_bits->currentData().toInt();
    opt.mp3Kbps = m_kbps->currentData().toInt();

    QProgressDialog prog(QStringLiteral("Exporting…"), QStringLiteral("Cancel"), 0, 1000, this);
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
        QMessageBox::warning(this, windowTitle(), err.isEmpty() ? QStringLiteral("Export failed.") : err);
        return;
    }
    accept();
    if (QMessageBox::question(parentWidget(), windowTitle(), QStringLiteral("Export finished. Open the folder?")) == QMessageBox::Yes)
        QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
}

} // namespace halfstar
