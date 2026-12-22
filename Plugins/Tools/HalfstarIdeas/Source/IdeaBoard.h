#pragma once
// The window of the plugin: the ideas that were kept, and the bars to keep
#include "Ideas.h"

#include <QObject>
#include <QVariantList>

namespace halfstar {

class IdeaBoard : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList list READ list NOTIFY changed)      // [{ name, about, listen }]
    Q_PROPERTY(QString place READ place NOTIFY changed)         // the bars that would be kept
    Q_PROPERTY(QString suggested READ suggested NOTIFY changed)
    Q_PROPERTY(bool inKey MEMBER m_inKey NOTIFY changed)
    Q_PROPERTY(QString problem READ problem NOTIFY changed)
public:
    explicit IdeaBoard(QObject* parent = nullptr) : QObject(parent) {}
    QVariantList list() const { return m_list; }
    QString place() const { return m_place; }
    QString suggested() const { return m_suggested; }
    QString problem() const { return m_problem; }

    void start();
    Q_INVOKABLE bool exists(const QString& name) const { return ideas::exists(name.trimmed()); }
    Q_INVOKABLE bool keep(const QString& name);         // instead of the one that has this name
    Q_INVOKABLE void listen(const QString& name);
    Q_INVOKABLE void stop();
    Q_INVOKABLE bool add(const QString& name);          // where the loop section begins
    Q_INVOKABLE void remove(const QString& name);

signals:
    void changed();
    void openRequested();

private:
    void read();
    bool fail(const QString& why) { m_problem = why; emit changed(); return false; }
    QVariantList m_list;
    QString m_place, m_suggested, m_problem;
    bool m_inKey = true;
};

} // namespace halfstar
