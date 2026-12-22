#pragma once
// QML singleton "Mixes": several mixes of the song, to compare (see core/Mixes.h)
#include <QObject>
#include <QVariantList>
#include <QVariantMap>
#include <vector>

#include "core/MixCheck.h"

namespace halfstar {

class MixesController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList list READ list NOTIFY changed)      // [{ id, name }]; empty: a single mix
    Q_PROPERTY(int current READ current NOTIFY changed)
public:
    explicit MixesController(QObject* parent = nullptr);
    QVariantList list() const { return m_list; }
    int current() const { return m_current; }
    Q_INVOKABLE void add();         // keeps this mix, and goes on in a copy
    Q_INVOKABLE void go(int id);
    Q_INVOKABLE void next();        // from one to the other, around
    Q_INVOKABLE void rough();       // the faders where such tracks usually are (core/RoughMix.h)
    // Listens to the song and says what is wrong (core/MixCheck.h)
    Q_PROPERTY(QVariantList findings READ findings NOTIFY checked)      // [{ title, text, fix, done, track }]
    QVariantList findings() const;
    Q_INVOKABLE bool check();
    Q_INVOKABLE void repair(int index);
    // The whole song is listened to, and its master set (core/Finish.h). tone: 0..1
    Q_PROPERTY(QVariantMap finished READ finished NOTIFY finishedChanged)       // { before, after, peak, held, tone: [], error }
    QVariantMap finished() const { return m_finished; }
    Q_INVOKABLE void finish(double lufs, double tone, bool likeReference);
    Q_INVOKABLE void forgetFinished() { m_finished.clear(); emit finishedChanged(); }
    Q_INVOKABLE void rename(int id);
    Q_INVOKABLE void remove(int id);

signals:
    void changed();
    void checked();
    void finishedChanged();

private:
    void rebuild();
    void follow(const QString& label);      // the project changed: plugins, window and history
    QVariantList m_list;
    QVariantMap m_finished;
    int m_current = 0;
    std::vector<mixcheck::Finding> m_findings;
    std::vector<bool> m_repaired;
};

} // namespace halfstar
