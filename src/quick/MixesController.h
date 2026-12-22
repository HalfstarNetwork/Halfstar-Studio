#pragma once
// QML singleton "Mixes": several mixes of the song, to compare (see core/Mixes.h)
#include <QObject>
#include <QVariantList>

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
    Q_INVOKABLE void rename(int id);
    Q_INVOKABLE void remove(int id);

signals:
    void changed();

private:
    void rebuild();
    void follow(const QString& label);      // the project changed: plugins, window and history
    QVariantList m_list;
    int m_current = 0;
};

} // namespace halfstar
