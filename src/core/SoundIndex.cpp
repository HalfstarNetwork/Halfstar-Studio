#include "SoundIndex.h"
#include "core/SaveFile.h"

#include <QCoreApplication>
#include <QDataStream>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QStandardPaths>
#include <algorithm>
#include <array>
#include <chrono>

namespace halfstar {

static constexpr quint32 kFormat = 0x48535831;   // to be changed with SoundInfo or the analysis
static constexpr int kMostFiles = 40000;         // of a folder: it may be a whole disk

SoundIndex& SoundIndex::get() {
    static SoundIndex i;
    return i;
}

SoundIndex::SoundIndex() {
    load();
    m_tell.setSingleShot(true);
    m_tell.setInterval(500);
    connect(&m_tell, &QTimer::timeout, this, &SoundIndex::changed);
    if (qApp) connect(qApp, &QCoreApplication::aboutToQuit, this, &SoundIndex::stop);
    qAddPostRoutine([] { get().stop(); });      // and without an event loop: the thread must not outlive what it uses
}

SoundIndex::~SoundIndex() { stop(); }

void SoundIndex::stop() {
    {
        std::lock_guard g(m_mutex);
        m_stop = true;
    }
    m_wake.notify_all();
    if (m_thread.joinable()) m_thread.join();
    save();
}

// A loop is as full at its end as at its start; a chord or a crash dies away
static bool playsThrough(const Sample& s) {
    std::array<double, 4> part {};
    const int n = s.frames();
    for (int i = 0; i < n; ++i) part[size_t(qint64(i) * 4 / n)] += s.left[size_t(i)] * s.left[size_t(i)] + s.right[size_t(i)] * s.right[size_t(i)];
    const auto [least, most] = std::minmax_element(part.begin(), part.end());
    return *least > *most * 0.1;    // 10 dB
}

SoundInfo SoundIndex::analyse(const QString& path) {
    SoundInfo i;
    const SamplePtr s = SampleCache::decodeFile(path, 48000.f);
    if (!s) return i;
    i.seconds = float(s->seconds());
    const double named = SampleCache::bpmInName(path);
    const QString name = QFileInfo(path).completeBaseName();
    if (named > 0) {
        i.bpm = float(named);
        i.loop = true;
    } else if (i.seconds > 1.5f && i.seconds <= 60.f) {
        const auto t = analysis::tempo(*s);
        const bool beat = playsThrough(*s) && (t.confidence > 0.5f || (t.confidence > 0.33f && SampleCache::detectTransients(*s).size() >= 3));
        i.loop = beat || name.contains(QStringLiteral("loop"), Qt::CaseInsensitive);
        if (beat) i.bpm = float(t.bpm);
    }
    i.key = analysis::keyInName(path);
    if (!i.key.valid() && i.seconds > 0.4f) if (const auto heard = analysis::key(*s); heard.melodic >= 0.65f && heard.confidence >= 0.6f) i.key = heard;
    i.timbre = analysis::timbre(*s);
    return i;
}

std::optional<SoundInfo> SoundIndex::info(const QString& path) const {
    std::lock_guard g(m_mutex);
    const auto it = m_entries.constFind(path);
    return it == m_entries.constEnd() ? std::nullopt : std::optional(it->info);
}

void SoundIndex::want(const QStringList& paths, bool first) {
    {
        std::lock_guard g(m_mutex);
        if (m_stop) return;
        QStringList fresh;
        for (const QString& p : paths) if (!m_checked.contains(p)) { m_checked.insert(p); fresh << p; }
        if (first) {
            // those that were waiting go before the others too
            const QSet<QString> asked(paths.begin(), paths.end());
            std::stable_partition(m_queue.begin(), m_queue.end(), [&](const QString& p) { return asked.contains(p); });
            m_queue.insert(m_queue.begin(), fresh.begin(), fresh.end());
        }
        else m_queue.insert(m_queue.end(), fresh.begin(), fresh.end());
        m_pending = int(m_queue.size());
        if (!m_thread.joinable()) m_thread = std::thread([this] { run(); });
    }
    m_wake.notify_all();
}

void SoundIndex::wantFolder(const QString& folder) {
    {
        std::lock_guard g(m_mutex);
        if (m_stop) return;
        m_folders.push_back(folder);
        if (!m_thread.joinable()) m_thread = std::thread([this] { run(); });
    }
    m_wake.notify_all();
}

void SoundIndex::run() {
    using namespace std::chrono;
    const auto tell = [this] { QMetaObject::invokeMethod(this, [this] { if (!m_tell.isActive()) m_tell.start(); }, Qt::QueuedConnection); };
    for (;;) {
        QString path, folder;
        {
            std::unique_lock g(m_mutex);
            if (m_queue.empty() && m_folders.empty() && m_unsaved) { g.unlock(); save(); g.lock(); }
            m_wake.wait(g, [this] { return m_stop || !m_queue.empty() || !m_folders.empty(); });
            if (m_stop) return;
            if (!m_folders.empty()) { folder = m_folders.front(); m_folders.pop_front(); }
            else { path = m_queue.front(); m_queue.pop_front(); m_pending = int(m_queue.size()); }
        }
        if (!folder.isEmpty()) {
            QStringList found;
            QDirIterator it(folder, { "*.wav", "*.mp3", "*.flac", "*.ogg", "*.aif", "*.aiff" }, QDir::Files, QDirIterator::Subdirectories);
            while (it.hasNext() && !m_stop && found.size() < kMostFiles) found << it.next();
            want(found);
            continue;
        }
        const QFileInfo fi(path);
        const qint64 modified = fi.lastModified().toMSecsSinceEpoch(), size = fi.size();
        {
            std::lock_guard g(m_mutex);
            const auto it = m_entries.constFind(path);
            if (it != m_entries.constEnd() && it->modified == modified && it->size == size) { if (m_queue.empty()) tell(); continue; }
        }
        const auto start = steady_clock::now();
        const Entry e { modified, size, analyse(path) };
        {
            std::unique_lock g(m_mutex);
            m_entries.insert(path, e);
            m_unsaved = true;
            tell();
            // Half of the time at most: the music comes first
            m_wake.wait_for(g, steady_clock::now() - start, [this] { return m_stop.load(); });
            if (m_stop) return;
        }
    }
}

QStringList SoundIndex::similar(const QString& path, const QStringList& among, int count) const {
    std::lock_guard g(m_mutex);
    const auto self = m_entries.constFind(path);
    if (self == m_entries.constEnd() || self->info.seconds <= 0) return {};
    std::vector<std::pair<float, QString>> found;
    for (const QString& p : among) {
        if (p == path) continue;
        const auto it = m_entries.constFind(p);
        if (it != m_entries.constEnd() && it->info.seconds > 0) found.push_back({ analysis::difference(self->info.timbre, it->info.timbre), p });
    }
    std::sort(found.begin(), found.end());
    QStringList out;
    for (const auto& [d, p] : found) if (out.size() < count) out << p;
    return out;
}

QStringList SoundIndex::known(const QString& folder) const {
    const QString root = QDir(folder).absolutePath() + QLatin1Char('/');
    std::lock_guard g(m_mutex);
    QStringList out;
    for (auto it = m_entries.constBegin(); it != m_entries.constEnd(); ++it) if (it.key().startsWith(root)) out << it.key();
    return out;
}

// ---------------------------------------------------------------------------
// Between sessions
// ---------------------------------------------------------------------------
QString SoundIndex::file() { return QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/sounds.dat"); }

void SoundIndex::save() {
    std::lock_guard g(m_mutex);
    if (!m_unsaved.exchange(false)) return;
    QDir().mkpath(QFileInfo(file()).absolutePath());
    QByteArray content;
    QDataStream out(&content, QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_6_4);
    out << kFormat << qint32(m_entries.size());
    for (auto it = m_entries.constBegin(); it != m_entries.constEnd(); ++it) {
        const SoundInfo& i = it->info;
        out << it.key() << it->modified << it->size << i.seconds << i.bpm << i.loop << qint32(i.key.root) << qint32(i.key.scale) << i.key.confidence;
        for (const float v : i.timbre) out << v;
    }
    saveFile(file(), content);
}

void SoundIndex::load() {
    QFile f(file());
    if (!f.open(QIODevice::ReadOnly)) return;
    QDataStream in(&f);
    in.setVersion(QDataStream::Qt_6_4);
    quint32 format = 0;
    qint32 count = 0;
    in >> format >> count;
    if (format != kFormat) return;      // another version: it is listened to again
    for (int n = 0; n < count && in.status() == QDataStream::Ok; ++n) {
        QString path;
        Entry e;
        qint32 root = -1, scale = 0;
        in >> path >> e.modified >> e.size >> e.info.seconds >> e.info.bpm >> e.info.loop >> root >> scale >> e.info.key.confidence;
        for (float& v : e.info.timbre) in >> v;
        e.info.key.root = root;
        e.info.key.scale = ScaleType(std::clamp(int(scale), 0, int(ScaleType::Count) - 1));
        if (in.status() == QDataStream::Ok) m_entries.insert(path, e);
    }
}

} // namespace halfstar
