#pragma once
// QML singleton "Share": sends exports and projects with the sharing plugins
#include "core/PluginOptions.h"

#include <QObject>
#include <QVariantList>

namespace halfstar {

class ShareController : public QObject {
    Q_OBJECT
    // [{ id, name, icon, color, plugin, connected, account, hint, music, projects, privacy }]
    Q_PROPERTY(QVariantList targets READ targets NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(bool connecting READ connecting NOTIFY changed)
    Q_PROPERTY(qreal progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(QString link READ link NOTIFY changed)       // where the last upload is
    Q_PROPERTY(bool sent READ sent NOTIFY changed)
public:
    explicit ShareController(QObject* parent = nullptr);
    QVariantList targets() const;
    bool busy() const { return m_busy; }
    bool connecting() const { return m_connecting; }
    qreal progress() const { return m_progress; }
    QString error() const { return m_error; }
    QString link() const { return m_link; }
    bool sent() const { return m_sent; }

    Q_INVOKABLE void reset();
    Q_INVOKABLE void connectAccount(const QString& id);
    Q_INVOKABLE void cancelConnect(const QString& id);
    Q_INVOKABLE void disconnectAccount(const QString& id);
    Q_INVOKABLE void sendFile(const QString& id, const QString& file, const QString& title, const QString& description, const QString& genre, bool isPrivate);
    Q_INVOKABLE void sendProject(const QString& id);        // zipped with its sounds
    Q_INVOKABLE void cancel();

signals:
    void changed();
    void progressChanged();

private:
    ShareTarget* find(const QString& id) const;
    void start(ShareTarget* t, const ShareJob& job, const QString& temporary = {});
    ShareTarget* m_current = nullptr;
    bool m_busy = false, m_connecting = false, m_sent = false;
    qreal m_progress = 0;
    QString m_error, m_link;
};

} // namespace halfstar
