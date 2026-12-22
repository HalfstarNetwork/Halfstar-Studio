#include "PluginScanner.h"
#include "Vst2Host.h"
#include "core/PluginManager.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QProcess>
#include <QSaveFile>
#include <QSettings>
#include <QThread>
#include <QUuid>
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <thread>

#ifdef _WIN32
#include <windows.h>
#endif

namespace halfstar {

static const QString kKnown = QStringLiteral("plugins/known");
static constexpr int kTogether = 2;

static QJsonArray toJson(const QList<PluginDescription>& list) {
    QJsonArray out;
    for (const PluginDescription& d : list) out << QJsonObject { { "name", d.name }, { "vendor", d.vendor }, { "path", d.path }, { "instrument", d.instrument }, { "format", d.format } };
    return out;
}
static QList<PluginDescription> fromJson(const QJsonArray& list) {
    QList<PluginDescription> out;
    for (const auto& one : list) if (const QJsonObject v = one.toObject(); !v.isEmpty()) out << PluginDescription { v["name"].toString(), v["vendor"].toString(), v["path"].toString(), v["instrument"].toBool(), v["format"].toString() };
    return out;
}

PluginScanner& PluginScanner::instance() {
    // Gone with the application, before what it uses
    static QPointer<PluginScanner> scanner;
    if (!scanner) {
        scanner = new PluginScanner;
        scanner->setParent(qApp);
    }
    return *scanner;
}

PluginScanner::PluginScanner() {
    load();
    m_tell.setSingleShot(true);
    m_tell.setInterval(700);
    connect(&m_tell, &QTimer::timeout, this, &PluginScanner::changed);
    connect(qApp, &QCoreApplication::aboutToQuit, this, &PluginScanner::stop);
}
PluginScanner::~PluginScanner() { stop(); }

void PluginScanner::stop() {
    m_waiting.clear();
    for (const auto& look : m_looking) {
        look->process->disconnect(this);
        look->process->kill();
        look->process->waitForFinished(2000);
        QFile::remove(look->answer);
    }
    m_looking.clear();
    if (m_search) { m_search->wait(); delete m_search; m_search = nullptr; }
    if (m_running) { m_running = false; save(); }
}

void PluginScanner::load() {
    const QJsonObject all = QJsonDocument::fromJson(QSettings().value(kKnown).toByteArray()).object();
    for (auto it = all.begin(); it != all.end(); ++it) {
        const QJsonObject one = it.value().toObject();
        m_known.insert(it.key(), { qint64(one["stamp"].toDouble()), one["problem"].toString(), fromJson(one["found"].toArray()) });
    }
}
void PluginScanner::save() const {
    QJsonObject all;
    for (auto it = m_known.begin(); it != m_known.end(); ++it) all.insert(it.key(), QJsonObject { { "stamp", double(it->stamp) }, { "problem", it->problem }, { "found", toJson(it->found) } });
    QSettings s;
    s.setValue(kKnown, QJsonDocument(all).toJson(QJsonDocument::Compact));
    for (const char* old : { "vst2/known", "vst2/refused", "vst2/looking" }) s.remove(QLatin1String(old));
}

QList<PluginDescription> PluginScanner::list() const {
    QList<PluginDescription> out;
    for (const Known& k : m_known) out << k.found;
    std::sort(out.begin(), out.end(), [](const PluginDescription& a, const PluginDescription& b) {
        const int by = a.name.compare(b.name, Qt::CaseInsensitive);
        if (by) return by < 0;
        return a.format != b.format ? a.format > b.format : a.path < b.path;    // VST3 first when a plugin has both
    });
    return out;
}
QList<PluginScanner::Problem> PluginScanner::problems() const {
    QList<Problem> out;
    for (auto it = m_known.begin(); it != m_known.end(); ++it) if (!it->problem.isEmpty()) out << Problem { it.key(), it->problem };
    std::sort(out.begin(), out.end(), [](const Problem& a, const Problem& b) { return a.file < b.file; });
    return out;
}
QString PluginScanner::current() const { return m_looking.empty() ? QString() : QFileInfo(m_looking.front()->file.path).completeBaseName(); }

// Not on the main thread: folders can be on a disk that sleeps, or on another computer
QList<PluginScanner::File> PluginScanner::files(const QStringList& folders, const QString& own) {
    QList<File> out;
    QSet<QString> seen;
    const auto add = [&](const QString& path, qint64 stamp) { if (!seen.contains(path)) { seen << path; out << File { path, stamp }; } };
    for (const QString& root : folders) {
        QDirIterator it(root, QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories | QDirIterator::FollowSymlinks);
        while (it.hasNext()) {
            const QString path = it.next();
            if (path.contains(QStringLiteral(".vst3/"), Qt::CaseInsensitive) || (!own.isEmpty() && path.startsWith(own))) continue;
            const QFileInfo info = it.fileInfo();
            if (path.endsWith(QStringLiteral(".vst3"), Qt::CaseInsensitive)) {
                qint64 stamp = info.lastModified().toSecsSinceEpoch();
                // A folder does not change when what is deep inside does
                if (info.isDir()) for (QDirIterator in(path + QStringLiteral("/Contents"), QDir::Files, QDirIterator::Subdirectories); in.hasNext();) {
                    const QString file = in.next();
                    if (file.endsWith(QStringLiteral(".vst3")) || file.endsWith(QStringLiteral(".so"))) stamp = std::max(stamp, in.fileInfo().lastModified().toSecsSinceEpoch());
                }
                add(path, stamp);
            } else if (info.isFile() && vst2::isPlugin(path)) add(path, info.lastModified().toSecsSinceEpoch());
        }
    }
    return out;
}

void PluginScanner::refresh(bool again) {
    m_retry |= again;
    if (m_running) { m_again = true; return; }
    if (!PluginHost::available()) return;
    m_running = true;
    m_again = false;
    if (m_retry) for (Known& k : m_known) if (!k.problem.isEmpty()) k.stamp = -1;
    m_retry = false;
    emit progress();
    const QStringList folders = PluginHost::searchPaths();
    const QString own = QDir(PluginManager::appPluginsDir()).absolutePath() + QLatin1Char('/');
    auto* result = new QList<File>;
    m_search = QThread::create([result, folders, own] { *result = files(folders, own); });
    connect(m_search, &QThread::finished, this, [this, result] {
        const std::unique_ptr<QList<File>> list(result);
        if (!m_search) return;
        m_search->deleteLater();
        m_search = nullptr;
        found(*list);
    });
    m_search->start(QThread::LowPriority);
}

void PluginScanner::found(const QList<File>& files) {
    QHash<QString, Known> still;
    for (const File& f : files) {
        const auto it = m_known.constFind(f.path);
        if (it != m_known.constEnd()) still.insert(f.path, *it);        // one that was updated stays in the list meanwhile
        if (it == m_known.constEnd() || it->stamp != f.stamp) m_waiting << f;
    }
    const bool gone = still.size() != m_known.size();
    m_known = still;
    if (gone) emit changed();
    next();
}

void PluginScanner::next() {
    while (!m_waiting.isEmpty() && int(m_looking.size()) < kTogether) {
        auto look = std::make_unique<Look>();
        Look* one = look.get();
        one->file = m_waiting.takeFirst();
        one->answer = QDir::temp().filePath(QStringLiteral("halfstar-plugin-%1.json").arg(QUuid::createUuid().toString(QUuid::WithoutBraces)));
        one->process = std::make_unique<QProcess>();
        QProcess* p = one->process.get();
        p->setProcessChannelMode(QProcess::MergedChannels);
        p->setStandardOutputFile(QProcess::nullDevice());
        p->setStandardInputFile(QProcess::nullDevice());
#ifdef _WIN32
        // The song that plays comes first
        p->setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* a) { a->flags |= BELOW_NORMAL_PRIORITY_CLASS | CREATE_NO_WINDOW; });
#endif
        connect(p, &QProcess::finished, this, [this, one](int code, QProcess::ExitStatus status) { finished(one, status == QProcess::NormalExit && code == 0); });
        connect(p, &QProcess::errorOccurred, this, [this, one](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) QMetaObject::invokeMethod(this, [this, one] { finished(one, false); }, Qt::QueuedConnection); });
        one->timer.setSingleShot(true);
        connect(&one->timer, &QTimer::timeout, this, [one] { one->late = true; one->process->kill(); });
        one->timer.start(m_timeout);
        m_looking.push_back(std::move(look));
        p->start(QCoreApplication::applicationFilePath(), { QStringLiteral("--describe-plugin"), one->file.path, one->answer });
    }
    emit progress();
    if (!m_looking.empty() || !m_waiting.isEmpty()) return;
    m_running = false;
    save();
    m_tell.stop();
    emit changed();
    emit progress();
    if (m_again) refresh();
}

void PluginScanner::finished(Look* look, bool good) {
    const auto at = std::find_if(m_looking.begin(), m_looking.end(), [&](const auto& l) { return l.get() == look; });
    if (at == m_looking.end()) return;
    Known k;
    k.stamp = look->file.stamp;
    QFile answer(look->answer);
    const bool told = answer.open(QIODevice::ReadOnly);
    const QJsonDocument doc = told ? QJsonDocument::fromJson(answer.readAll()) : QJsonDocument();
    answer.close();
    // What it said is right, even if it could not leave properly
    if (doc.isArray()) k.found = fromJson(doc.array());
    else k.problem = look->late ? QStringLiteral("It took too long to open. It may be waiting for its licence: open it once in its own application, then scan again.")
                   : good ? QStringLiteral("It could not be opened.") : QStringLiteral("It stopped while it was being opened.");
    QFile::remove(look->answer);
    m_known.insert(look->file.path, k);
    look->process.release()->deleteLater();     // we are in one of its signals
    m_looking.erase(at);
    if (++m_count % 20 == 0) save();
    if (!k.found.isEmpty() && !m_tell.isActive()) m_tell.start();
    next();
}

int PluginScanner::describe(const QString& file, const QString& to) {
#ifdef _WIN32
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);     // no message: the application says it
#endif
    // Nobody waits for the answer any more when the application is gone
    std::thread([] { std::this_thread::sleep_for(std::chrono::seconds(90)); std::_Exit(1); }).detach();
    const QJsonDocument doc(toJson(PluginHost::describe(file)));
    QSaveFile out(to);
    const bool good = out.open(QIODevice::WriteOnly) && out.write(doc.toJson(QJsonDocument::Compact)) > 0 && out.commit();
    // Some plugins hang when they are asked to leave
#ifdef _WIN32
    TerminateProcess(GetCurrentProcess(), good ? 0 : 1);
#endif
    std::_Exit(good ? 0 : 1);
}

} // namespace halfstar
