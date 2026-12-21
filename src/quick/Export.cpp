#include "Export.h"
#include "core/App.h"
#include "core/Extensions.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QRegularExpression>
#include <QSettings>
#include <QUrl>

namespace halfstar {

ExportController::ExportController(QObject* parent) : QObject(parent) {
    m_folder = QSettings().value("export/folder", App::userDir() + "/Exports").toString();
}

bool ExportController::mp3Available() const { return Extensions::get().encoder(QStringLiteral("mp3")) != nullptr; }

QString ExportController::projectTitle() const {
    auto g = App::get().project().lock();
    return App::get().project().title;
}

QString ExportController::scopeText() const {
    bool empty;
    { auto g = App::get().project().lock(); empty = App::get().project().clips.empty(); }
    return empty ? QStringLiteral("The arrangement is empty: the loop section will be exported.")
                 : QStringLiteral("The whole arrangement will be exported, from bar 1 to the last clip, plus 2 seconds for reverb tails.");
}

void ExportController::browse() {
    const QString d = QFileDialog::getExistingDirectory(nullptr, QStringLiteral("Export folder"), m_folder);
    if (!d.isEmpty()) setFolder(d);
}

int ExportController::defaultMp3() const { return std::max(0, int(QStringList { "320 kbps", "256 kbps", "192 kbps" }.indexOf(pluginOption(QStringLiteral("HalfstarMp3"), QStringLiteral("quality")).toString()))); }

void ExportController::openFolder() { QDesktopServices::openUrl(QUrl::fromLocalFile(m_folder)); }

QString ExportController::run(const QString& rawName, bool wav, int bits, bool mp3, int kbps, bool stems) {
    if (!wav && !mp3 && !stems) return QStringLiteral("Select at least one format.");
    if (m_busy) return QStringLiteral("An export is already running.");
    QString name = rawName.trimmed();
    if (name.isEmpty()) name = QStringLiteral("Beat");
    name.replace(QRegularExpression(QStringLiteral("[\\\\/:*?\"<>|]")), "_");
    QDir().mkpath(m_folder);
    QSettings().setValue("export/folder", m_folder);

    AudioEngine::ExportOptions opt;
    if (wav) opt.wavPath = QDir(m_folder).filePath(name + ".wav");
    if (mp3 && mp3Available()) opt.mp3Path = QDir(m_folder).filePath(name + ".mp3");
    if (stems) opt.stemsDir = QDir(m_folder).filePath(name + QStringLiteral(" - stems"));
    opt.bits = bits;
    opt.mp3Kbps = kbps;

    m_busy = true;
    m_cancel = false;
    m_progress = 0;
    emit busyChanged();
    emit progressChanged();
    QString err;
    const bool ok = App::get().engine().exportSong(opt, [this](double f) {
        m_progress = f;
        emit progressChanged();
        QCoreApplication::processEvents();
        return !m_cancel;
    }, &err);
    m_busy = false;
    m_lastFile = !ok ? QString() : !opt.wavPath.isEmpty() ? opt.wavPath : opt.mp3Path;
    emit busyChanged();
    if (ok) return {};
    if (m_cancel) return QStringLiteral("Export cancelled.");
    return err.isEmpty() ? QStringLiteral("Export failed.") : err;
}

} // namespace halfstar
