#pragma once
// The list of the plugins installed on the computer. Each new file is looked at by another process,
// in the background: one that is slow, asks for its licence, or crashes stops neither the song nor
// the application, and one that is playing is not disturbed. What was found is remembered.
#include "PluginHost.h"

#include <QHash>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <memory>
#include <vector>

class QProcess;
class QThread;

namespace halfstar {

class PluginScanner : public QObject {
    Q_OBJECT
public:
    static PluginScanner& instance();       // main thread
    ~PluginScanner() override;

    QList<PluginDescription> list() const;  // what is known now, at once
    bool running() const { return m_running; }
    int left() const { return int(m_waiting.size() + m_looking.size()); }
    QString current() const;                // the name of one that is being looked at
    struct Problem { QString file, why; };
    QList<Problem> problems() const;
    // Looks for what is new. again: also tries those that had a problem
    void refresh(bool again = false);
    void setTimeout(int ms) { m_timeout = ms; }

    // The other process: "--describe-plugin <file> <where to write what it is>"
    static int describe(const QString& file, const QString& to);

signals:
    void changed();         // the list
    void progress();

private:
    PluginScanner();
    struct File { QString path; qint64 stamp = 0; };
    struct Known { qint64 stamp = 0; QString problem; QList<PluginDescription> found; };
    struct Look { File file; std::unique_ptr<QProcess> process; QString answer; QTimer timer; bool late = false; };
    static QList<File> files(const QStringList& folders, const QString& own);
    void found(const QList<File>& files);
    void next();
    void finished(Look* look, bool good);
    void load();
    void save() const;
    void stop();
    QHash<QString, Known> m_known;
    QList<File> m_waiting;
    std::vector<std::unique_ptr<Look>> m_looking;
    QThread* m_search = nullptr;
    QTimer m_tell;          // many are found in a second: told together
    bool m_running = false, m_again = false, m_retry = false;
    int m_timeout = 60000, m_count = 0;
};

} // namespace halfstar
