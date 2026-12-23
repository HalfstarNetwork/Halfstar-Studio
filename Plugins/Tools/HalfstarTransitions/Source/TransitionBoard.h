#pragma once
// The window that adds a transition: into which part of the song, a sound or a movement of a track, how long
#include "Moves.h"
#include "Sweeps.h"
#include "core/Project.h"

#include <QObject>
#include <QVariantList>

namespace halfstar {

class TransitionBoard : public QObject {
    Q_OBJECT
    Q_PROPERTY(QStringList places READ places NOTIFY changed)       // "Chorus, bar 9"
    Q_PROPERTY(int place READ place WRITE setPlace NOTIFY changed)
    Q_PROPERTY(int alike READ alike NOTIFY changed)                 // parts of the song with the same name
    Q_PROPERTY(QString part READ part NOTIFY changed)               // this name
    Q_PROPERTY(bool everywhere MEMBER m_everywhere NOTIFY changed)
    Q_PROPERTY(QVariantList kinds READ kinds NOTIFY changed)        // [{ name, hint }]
    Q_PROPERTY(int sounds READ sounds CONSTANT)                     // the first kinds are sounds, the others movements
    Q_PROPERTY(int kind READ kind WRITE setKind NOTIFY changed)
    Q_PROPERTY(bool moves READ moves NOTIFY changed)
    Q_PROPERTY(QStringList targets READ targets NOTIFY changed)     // what a movement is for: everything, or a track
    Q_PROPERTY(int target MEMBER m_target NOTIFY changed)
    Q_PROPERTY(int length MEMBER m_length NOTIFY changed)           // index in lengths
    Q_PROPERTY(QStringList lengths READ lengths CONSTANT)
    Q_PROPERTY(QString problem READ problem NOTIFY changed)
public:
    explicit TransitionBoard(QObject* parent = nullptr) : QObject(parent) {}

    QStringList places() const;
    int place() const { return m_place; }
    void setPlace(int i);
    int alike() const;
    QString part() const;
    QVariantList kinds() const;
    int sounds() const { return int(sweeps::Kind::Count); }
    int kind() const { return m_kind; }
    void setKind(int k);
    bool moves() const { return m_kind >= sounds(); }
    QStringList targets() const;
    QStringList lengths() const;
    QString problem() const { return m_problem; }

    void start();
    Q_INVOKABLE void listen();
    Q_INVOKABLE void stop();
    Q_INVOKABLE bool add();                 // false: see problem

signals:
    void changed();
    void openRequested();

private:
    struct Place { int tick; QString name; };
    struct Target { int track; QString name; };
    bool atEnd() const { return m_place == int(m_places.size()); }      // a movement may lead to the end of the song
    void endSong();
    int lengthTicks(const Project& p) const;
    bool addMove(const std::vector<int>& where);
    struct Made { QString path; int start = 0, length = 0; };
    // The sound for one place, in a file. Empty path: there is none, see problem
    Made make(int tick);
    bool fail(const QString& problem) { m_problem = problem; emit changed(); return false; }

    std::vector<Place> m_places;
    std::vector<Target> m_targets;
    int m_end = 0, m_target = 0, m_place = 0, m_kind = 0, m_length = 3, m_source = 0;
    bool m_everywhere = false;
    QString m_sourceName, m_problem;
    std::vector<std::pair<QString, QString>> m_files;       // what was already made, by what it was made from
};

} // namespace halfstar
