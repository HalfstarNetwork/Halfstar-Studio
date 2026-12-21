#pragma once
// Plugin manager (Qt Quick): the list of Halfstar plugins for the QML window
#include <QObject>
#include <QVariantList>

namespace halfstar {

class PluginsController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QStringList categories READ categories CONSTANT)
    Q_PROPERTY(bool restartRequired READ restartRequired NOTIFY changed)
public:
    explicit PluginsController(QObject* parent = nullptr);
    QStringList categories() const;
    bool restartRequired() const;
    // [{name, title, initial, tint, meta, description, extra, enabled, dir}]
    Q_INVOKABLE QVariantList plugins(const QString& category, const QString& query) const;
    Q_INVOKABLE void setEnabled(const QString& name, bool on);
    Q_INVOKABLE void openFolder(const QString& dir);
    Q_INVOKABLE void openUserFolder();
    Q_INVOKABLE void restart();
signals:
    void changed();
};

} // namespace halfstar
