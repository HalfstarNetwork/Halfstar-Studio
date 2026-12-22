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
    // What plugins add to the interface (see core/PluginOptions.h)
    Q_INVOKABLE QVariantList options(const QString& plugin) const;   // empty: no Options button
    // Plugins that have options, for Settings: [{name, title, description, icon, enabled, wanted}]
    Q_INVOKABLE QVariantList withOptions() const;
    Q_INVOKABLE void setOption(const QString& plugin, const QString& id, const QVariant& value);
    Q_INVOKABLE QVariantList actions(const QString& place) const;    // [{ index, text, icon, tip }], "" = all of them
    Q_INVOKABLE QVariantList views(const QString& place) const;      // [{ file, controller, key, title, icon, tip }]: what plugins draw themselves
    Q_INVOKABLE void run(int index);
    Q_INVOKABLE QVariantList menu() const;                           // [{ text, plugin, action }]: the Plugins menu
    Q_INVOKABLE QString titleOf(const QString& plugin) const;
    void addDescriptorActions();                                     // once, after the modules have started
signals:
    void changed();
    void optionsRequested(const QString& plugin);
};

} // namespace halfstar
