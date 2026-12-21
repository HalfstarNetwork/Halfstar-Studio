#pragma once
// QML singleton "Community": the registry, for the Community page of the plugin window
#include <QObject>
#include <QVariantList>

namespace halfstar {

class CommunityController : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool loading READ loading NOTIFY changed)
    Q_PROPERTY(QString message READ message NOTIFY changed)
public:
    explicit CommunityController(QObject* parent = nullptr);
    bool loading() const;
    QString message() const { return m_message; }
    // kind: "all", "pack", "plugin", "vst", "installed"
    Q_INVOKABLE QVariantList entries(const QString& kind, const QString& query) const;
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void install(const QString& id);
    Q_INVOKABLE void uninstall(const QString& id);
    Q_INVOKABLE void openPage(const QString& id);
    Q_INVOKABLE void contribute();         // how to add something to the list
signals:
    void changed();
private:
    QString m_message;
};

} // namespace halfstar
