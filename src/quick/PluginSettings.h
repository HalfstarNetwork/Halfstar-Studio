#pragma once
// The settings of a VST3 plugin from elsewhere that have a knob in the app
#include <QObject>
#include <QVariantList>

namespace halfstar {

class PluginSettings : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString prefix READ prefix WRITE setPrefix NOTIFY changed)   // "tr/3/v/", "fx/1/7/v/"
    Q_PROPERTY(QVariantList knobs READ knobs NOTIFY changed)                // see ParamBridge
    Q_PROPERTY(QString lastMoved READ lastMoved NOTIFY changed)             // in its window, and without a knob yet
public:
    explicit PluginSettings(QObject* parent = nullptr);
    QString prefix() const { return m_prefix; }
    void setPrefix(const QString& p);
    QVariantList knobs() const { return m_knobs; }
    QString lastMoved() const { return m_lastName; }

    Q_INVOKABLE QVariantList find(const QString& text) const;   // [{ id, name }]: the settings without a knob
    Q_INVOKABLE void add(const QString& id);                    // given by find()
    Q_INVOKABLE void addLastMoved();

signals:
    void changed();

private:
    void rebuild();
    QString m_prefix, m_last, m_lastName;
    QVariantList m_knobs;
};

} // namespace halfstar
