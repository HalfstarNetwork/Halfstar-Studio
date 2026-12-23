#include "Export.h"
#include "core/App.h"
#include "core/Extensions.h"
#include "core/SongTags.h"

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
    m_artist = QSettings().value("export/artist").toString();
}

void ExportController::setArtist(const QString& a) {
    if (a == m_artist) return;
    m_artist = a;
    QSettings().setValue("export/artist", a);
    emit artistChanged();
}

bool ExportController::mp3Available() const { return Extensions::get().encoder(QStringLiteral("mp3")) != nullptr; }

bool ExportController::flacAvailable() const { return Extensions::get().encoder(QStringLiteral("flac")) != nullptr; }

QString ExportController::projectTitle() const {
    auto g = App::get().project().lock();
    return App::get().project().title;
}

// "Midnight 140 BPM Cm": what a singer who receives a beat asks for first
QString ExportController::fileName() const {
    auto g = App::get().project().lock();
    const SongTags about = tagsOf(App::get().project(), QString());
    if (!named()) return about.title;
    return QStringLiteral("%1 %2 BPM %3").arg(about.title, QString::number(about.bpm, 'g', 5), about.key).trimmed();
}

static const QString kVoice = QStringLiteral("export/voiceTag"), kEvery = QStringLiteral("export/tagEvery"), kTagged = QStringLiteral("export/tagged"), kNamed = QStringLiteral("export/named");

QString ExportController::voiceTag() const { return QFileInfo(QSettings().value(kVoice).toString()).completeBaseName(); }
int ExportController::tagEvery() const { return QSettings().value(kEvery, 8).toInt(); }
void ExportController::setTagEvery(int bars) { QSettings().setValue(kEvery, bars); emit voiceTagChanged(); }
bool ExportController::tagged() const { return QSettings().value(kTagged, false).toBool() && !voiceTag().isEmpty(); }
void ExportController::setTagged(bool on) {
    QSettings().setValue(kTagged, on);
    if (on && voiceTag().isEmpty()) chooseVoiceTag();
    emit voiceTagChanged();
}
bool ExportController::named() const { return QSettings().value(kNamed, false).toBool(); }
void ExportController::setNamed(bool on) { QSettings().setValue(kNamed, on); emit namedChanged(); }

void ExportController::chooseVoiceTag() {
    const QString before = QSettings().value(kVoice).toString();
    const QString f = QFileDialog::getOpenFileName(nullptr, QStringLiteral("Your voice tag"), before.isEmpty() ? QString() : QFileInfo(before).absolutePath(), QStringLiteral("Audio (*.wav *.mp3 *.flac *.ogg *.aif *.aiff)"));
    if (f.isEmpty()) return;
    QSettings().setValue(kVoice, f);
    emit voiceTagChanged();
}

void ExportController::hearVoiceTag() { App::get().engine().previewSample(QSettings().value(kVoice).toString()); }

QStringList ExportController::parts() const {
    auto g = App::get().project().lock();
    const Project& p = App::get().project();
    const QString bars = QStringLiteral("bars %1 – %2").arg(p.loopStart / barTicks() + 1).arg(std::max(p.loopStart / barTicks() + 1, p.loopEnd / barTicks()));
    return { QStringLiteral("Whole song"), QStringLiteral("Loop section (%1)").arg(bars), QStringLiteral("Seamless loop (%1)").arg(bars) };
}

QString ExportController::scopeText(int part) const {
    if (part == 1) return QStringLiteral("Only the loop section, plus 2 seconds for reverb tails.");
    if (part == 2) return QStringLiteral("The loop section cut to the exact length, its tails folded over the beginning: it repeats without a gap in any software.");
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

static QString describe(const AudioEngine::ExportReport& r) {
    if (r.lufs <= Loudness::SILENCE) return QStringLiteral("The file is silent.");
    QString t = QStringLiteral("Loudness %1 LUFS · true peak %2 dB.").arg(r.lufs, 0, 'f', 1).arg(r.truePeak, 0, 'f', 1);
    if (r.heldByPeaks) t += QStringLiteral(" Its peaks do not leave room for more: put a Limiter on the master and raise its gain to go louder.");
    else if (r.truePeak > 0.05f) t += QStringLiteral(" It goes over 0 dB and will distort: lower the master, add a Limiter, or choose another level.");
    return t;
}

QString ExportController::run(const QString& rawName, bool wav, int bits, bool flac, int flacBits, bool mp3, int kbps, bool stems, int part, double level) {
    if (!wav && !flac && !mp3 && !stems) return QStringLiteral("Select at least one format.");
    if (m_busy) return QStringLiteral("An export is already running.");
    QString name = rawName.trimmed();
    if (name.isEmpty()) name = QStringLiteral("Beat");
    name.replace(QRegularExpression(QStringLiteral("[\\\\/:*?\"<>|]")), "_");
    QDir().mkpath(m_folder);
    QSettings().setValue("export/folder", m_folder);

    AudioEngine::ExportOptions opt;
    if (wav) opt.wavPath = QDir(m_folder).filePath(name + ".wav");
    if (flac && flacAvailable()) opt.flacPath = QDir(m_folder).filePath(name + ".flac");
    if (mp3 && mp3Available()) opt.mp3Path = QDir(m_folder).filePath(name + ".mp3");
    if (stems) opt.stemsDir = QDir(m_folder).filePath(name + QStringLiteral(" - stems"));
    opt.bits = bits;
    opt.flacBits = flacBits;
    opt.mp3Kbps = kbps;
    using Options = AudioEngine::ExportOptions;
    if (tagged() && (wav || flac || mp3)) {
        opt.voiceTag = QSettings().value(kVoice).toString();
        opt.tagEvery = tagEvery();
        // Told before the song is rendered
        if (QString why; !SampleCache::instance().get(opt.voiceTag, &why)) return QStringLiteral("Your voice tag could not be opened: %1").arg(why);
    }
    opt.part = part == 1 ? Options::Part::Section : part == 2 ? Options::Part::SeamlessSection : Options::Part::Song;
    opt.level = level == 0 ? Options::Level::AsMixed : level > 0 ? Options::Level::Peak : Options::Level::Loudness;
    if (level < 0) opt.lufs = float(level);

    m_busy = true;
    m_cancel = false;
    m_progress = 0;
    emit busyChanged();
    emit progressChanged();
    QString err;
    AudioEngine::ExportReport report;
    const bool ok = App::get().engine().exportSong(opt, [this](double f) {
        m_progress = f;
        emit progressChanged();
        QCoreApplication::processEvents();
        return !m_cancel;
    }, &err, &report);
    if (ok) {
        SongTags about;
        { auto g = App::get().project().lock(); about = tagsOf(App::get().project(), m_artist); }
        if (about.title.isEmpty() || about.title == QStringLiteral("Untitled")) about.title = name;
        for (const QString& file : { opt.wavPath, opt.flacPath, opt.mp3Path }) {
            if (file.isEmpty()) continue;
            tags::write(file, about);
            if (!opt.voiceTag.isEmpty()) tags::write(Options::beside(file, QStringLiteral(" (tagged)")), about);
        }
    }
    m_report = ok && (wav || flac || mp3) ? describe(report) : QString();
    m_busy = false;
    m_lastFile = !ok ? QString() : !opt.wavPath.isEmpty() ? opt.wavPath : !opt.flacPath.isEmpty() ? opt.flacPath : opt.mp3Path;
    emit busyChanged();
    if (ok) return {};
    if (m_cancel) return QStringLiteral("Export cancelled.");
    return err.isEmpty() ? QStringLiteral("Export failed.") : err;
}

} // namespace halfstar
