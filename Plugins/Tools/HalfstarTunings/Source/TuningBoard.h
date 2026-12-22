#pragma once
// The window of the plugin: the tuning of the song, its first note and its A
#include "core/Tuning.h"

#include <QObject>
#include <QVariantList>

namespace halfstar {

class TuningBoard : public QObject {
    Q_OBJECT
    Q_PROPERTY(QStringList names READ names NOTIFY changed)
    Q_PROPERTY(int current READ current NOTIFY changed)
    Q_PROPERTY(QString hint READ hint NOTIFY changed)
    Q_PROPERTY(int root READ root NOTIFY changed)
    Q_PROPERTY(double a4 READ a4 NOTIFY changed)
    Q_PROPERTY(QVariantList notes READ notes NOTIFY changed)        // one turn: [{ key, name, cents: from the piano, black }]
    Q_PROPERTY(QString track READ track NOTIFY changed)             // that plays them, empty: none can
public:
    explicit TuningBoard(QObject* parent = nullptr);

    QStringList names() const;
    int current() const;
    QString hint() const;
    int root() const { return m_tuning.root; }
    double a4() const { return m_tuning.a4; }
    QVariantList notes() const;
    QString track() const;

    void start() { read(); emit openRequested(); }
    Q_INVOKABLE void choose(int i);
    Q_INVOKABLE void setRoot(int root);
    Q_INVOKABLE void setA4(double hz, bool done);
    Q_INVOKABLE void openFile();
    bool load(const QString& path);
    Q_INVOKABLE void play(int key, bool on);

signals:
    void changed();
    void openRequested();

private:
    void read();
    void set(const Tuning& t, bool done);
    Tuning m_tuning;
};

} // namespace halfstar
