#pragma once
// The window of the plugin: the bars of the loop section get notes of their own, that change a little. They
// are heard while it is open, and come back as they were when it is closed without a yes
#include "Vary.h"

#include <QObject>
#include <QVariantList>
#include <map>
#include <set>

namespace halfstar {

class VariationBoard : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString place READ place NOTIFY changed)         // "Bars 9 – 16"
    Q_PROPERTY(QVariantList tracks READ tracks NOTIFY changed)  // [{ id, name, color, on, changes }]
    Q_PROPERTY(double amount READ amount WRITE setAmount NOTIFY changed)
    Q_PROPERTY(int number READ number NOTIFY changed)           // of the variation that is heard, from 1
public:
    explicit VariationBoard(QObject* parent = nullptr);

    QString place() const { return m_place; }
    QVariantList tracks() const;
    double amount() const { return m_amount; }
    void setAmount(double a);
    int number() const { return m_seed; }

    void start();
    Q_INVOKABLE void another(int by);           // the next one, or back to the one before
    Q_INVOKABLE void toggleTrack(int track);
    Q_INVOKABLE void accept();
    Q_INVOKABLE void cancel();

signals:
    void changed();
    void openRequested();
    void closeRequested();

private:
    struct Target { int track; QString name; QColor color; bool on; int changes; };
    void hear();

    std::vector<Target> m_targets;
    // What is touched, as it was: the clips with their place in the list, the patterns, and the clips that were
    // made. Something else may change in the song while the window is open: it is left alone
    std::vector<std::pair<size_t, Clip>> m_clips;
    std::vector<Pattern> m_patterns;
    std::set<int> m_made;
    // By pattern: its track, its notes before any variation, and what is played around it
    struct Source { int track; std::vector<Note> notes; variations::Music music; };
    std::map<int, Source> m_sources;
    QString m_place;
    double m_amount = 0.4;
    int m_seed = 1;
    int m_step = 0;             // of the history, when the window was opened
    bool m_open = false;
};

} // namespace halfstar
