#pragma once
// The window of the plugin: the syllables that were found in the picked clip, and what one of them sings
#include "Chops.h"
#include "audio/SampleEdit.h"

#include <QObject>
#include <QTemporaryDir>
#include <QVariantList>

namespace halfstar {

class ChopBoard : public QObject {
    Q_OBJECT
    Q_PROPERTY(QStringList chops READ chops NOTIFY changed)     // "C5, 0.3 s"
    Q_PROPERTY(int chosen READ chosen NOTIFY changed)
    Q_PROPERTY(QStringList styles READ styles CONSTANT)
    Q_PROPERTY(int style MEMBER m_style NOTIFY changed)
    Q_PROPERTY(bool hold MEMBER m_hold NOTIFY changed)
    Q_PROPERTY(QString place READ place NOTIFY changed)
public:
    explicit ChopBoard(QObject* parent = nullptr) : QObject(parent) {}
    QStringList chops() const;
    int chosen() const { return m_chosen; }
    QStringList styles() const;
    QString place() const { return m_place; }

    void start();                           // on the picked clip
    Q_INVOKABLE void choose(int i);         // and hears it
    Q_INVOKABLE void stop();
    Q_INVOKABLE bool write();

signals:
    void changed();
    void openRequested();

private:
    edit::NewSample cut(int i) const;
    std::vector<chops::Chop> m_chops;
    SamplePtr m_sound;
    QString m_path, m_name, m_place;
    QTemporaryDir m_listen;
    int m_chosen = 0, m_style = 0, m_heard = 0;
    unsigned m_seed = 0;
    bool m_hold = false;
};

} // namespace halfstar
