#pragma once
// The settings of a plugin from elsewhere that have a knob in the app
#include <QObject>
#include <QStringList>
#include <QVariantList>

namespace halfstar {

class PluginSettings : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString prefix READ prefix WRITE setPrefix NOTIFY changed)   // "tr/3/v/", "fx/1/7/v/"
    Q_PROPERTY(QVariantList knobs READ knobs NOTIFY changed)                // see ParamBridge
    Q_PROPERTY(QString lastMoved READ lastMoved NOTIFY changed)             // in its window, and without a knob yet
    Q_PROPERTY(QStringList programs READ programs NOTIFY changed)           // the sounds it came with
    Q_PROPERTY(int program READ program WRITE setProgram NOTIFY changed)
public:
    explicit PluginSettings(QObject* parent = nullptr);
    QString prefix() const { return m_prefix; }
    void setPrefix(const QString& p);
    QVariantList knobs() const { return m_knobs; }
    QString lastMoved() const { return m_lastName; }
    QStringList programs() const { return m_programs; }
    int program() const { return m_program; }
    void setProgram(int index);

    Q_INVOKABLE QVariantList find(const QString& text) const;   // [{ id, name }]: the settings without a knob
    Q_INVOKABLE void add(const QString& id);                    // given by find()
    Q_INVOKABLE void addLastMoved();

signals:
    void changed();

private:
    void rebuild();
    bool readPrograms();
    QString m_prefix, m_last, m_lastName;
    QVariantList m_knobs;
    QStringList m_programs;
    int m_program = -1;
};

} // namespace halfstar
