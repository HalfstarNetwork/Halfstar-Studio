#pragma once
// What is known of the sounds of the computer: length, tempo, key, how they sound. They are
// listened to in the background, one at a time, once: the results are kept between sessions.
#include "audio/SampleAnalysis.h"

#include <QHash>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <QTimer>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <optional>
#include <thread>

namespace halfstar {

struct SoundInfo {
    float seconds = 0;          // 0: the file could not be read
    float bpm = 0;              // of a loop
    bool loop = false;
    analysis::Key key;
    analysis::Timbre timbre {};
};

class SoundIndex : public QObject {
    Q_OBJECT
public:
    static SoundIndex& get();
    // Everything about one sound. Takes up to a second: not on the main thread
    static SoundInfo analyse(const QString& path);

    std::optional<SoundInfo> info(const QString& path) const;
    // Sounds to listen to when there is time; those of the front of the list first. Files that did
    // not change since the last time cost almost nothing
    void want(const QStringList& paths, bool first = false);
    void wantFolder(const QString& folder);     // with its sub-folders
    int pending() const { return m_pending; }

    // The sounds of `among` that sound the most like this one, closest first. Empty while this one
    // is not known
    QStringList similar(const QString& path, const QStringList& among, int count) const;
    QStringList known(const QString& folder) const;     // sounds of a folder, with its sub-folders

    void stop();                // ends the thread and saves; called when the app closes

signals:
    void changed();             // more is known; at most twice a second

private:
    SoundIndex();
    ~SoundIndex() override;
    struct Entry { qint64 modified = 0, size = 0; SoundInfo info; };
    void run();
    void load();
    void save();
    static QString file();

    mutable std::mutex m_mutex;
    std::condition_variable m_wake;
    std::deque<QString> m_queue, m_folders;
    QSet<QString> m_checked;    // compared with their file since the app started, or waiting for it
    QHash<QString, Entry> m_entries;
    std::atomic<bool> m_stop { false }, m_unsaved { false };
    std::atomic<int> m_pending { 0 };
    QTimer m_tell;
    std::thread m_thread;
};

} // namespace halfstar
