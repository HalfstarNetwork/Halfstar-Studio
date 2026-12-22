#pragma once
// Hears a template before it is chosen: its first bars are played by an engine of their own, away from
// the project that is open, then kept for the next time
#include "audio/AudioEngine.h"
#include "core/Project.h"

#include <QHash>
#include <QObject>
#include <QTemporaryDir>
#include <QTimer>

namespace halfstar {

class SongPreview : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString current READ current NOTIFY changed)     // the template that is heard, or about to be; "" none
    Q_PROPERTY(bool preparing READ preparing NOTIFY changed)
public:
    explicit SongPreview(QObject* parent = nullptr);
    QString current() const { return m_current; }
    bool preparing() const { return m_preparing; }
    Q_INVOKABLE void toggle(const QString& templateId);
    Q_INVOKABLE void stop();
    void forget() { m_known.clear(); }      // templates were changed

signals:
    void changed();

private:
    void next();
    QString render(const QString& templateId);      // the file, "" when it was stopped or could not be done
    QString m_current;
    bool m_preparing = false;
    QTemporaryDir m_folder;
    QHash<QString, QString> m_known;
    int m_count = 0;
    QTimer m_watch;         // the end of the sound
};

} // namespace halfstar
