#pragma once
// The window that takes the sound of a clip apart: works in the background, then writes the parts on new tracks
#include "Separation.h"
#include "core/Project.h"

#include <QObject>
#include <QThreadPool>
#include <QVariantList>
#include <atomic>

namespace halfstar {

class Splitter : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList ways READ ways CONSTANT)            // [{ name, hint }]
    Q_PROPERTY(int way MEMBER m_way NOTIFY changed)
    Q_PROPERTY(QString sound READ sound NOTIFY changed)         // what is split
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(QString problem READ problem NOTIFY changed)
public:
    explicit Splitter(QObject* parent = nullptr) : QObject(parent) { m_pool.setMaxThreadCount(1); }
    ~Splitter() override { cancel(); m_pool.waitForDone(); }

    QVariantList ways() const;
    QString sound() const;
    bool busy() const { return m_busy; }
    double progress() const { return m_progress; }
    QString problem() const { return m_problem; }

    void start();                       // on the picked clip
    Q_INVOKABLE void split();
    Q_INVOKABLE void cancel() { m_stop = true; }

signals:
    void changed();
    void progressChanged();
    void openRequested();
    void done();                        // the parts are on their tracks

private:
    struct Part { QString name, path; };
    void finish(const std::vector<Part>& parts, const QString& problem);

    QThreadPool m_pool;
    std::atomic<bool> m_stop { false };
    std::atomic<double> m_progress { 0 };
    bool m_busy = false;
    int m_way = 0, m_clip = 0;
    QString m_path, m_problem;
};

namespace separation {
// The clips of a track that play a file, played by new tracks instead, one for each part. The mix of the
// track is copied, and its clips are muted. Returns the new tracks. The project is locked by the caller
std::vector<int> toTracks(Project& p, int track, const QString& file, const std::vector<std::pair<QString, QString>>& parts);
}

} // namespace halfstar
