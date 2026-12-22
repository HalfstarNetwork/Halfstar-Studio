#pragma once
// The project at one moment of its history.
//
// The notes are nearly all of a project, and an edit changes one pattern at most: each pattern has a
// text of its own, that snapshots share until it changes. The sound waits only while the project is
// copied; the texts are written afterwards.
#include "Project.h"

#include <QHash>

namespace halfstar {

struct Snapshot {
    QByteArray song;                                    // everything but the patterns
    std::vector<std::pair<int, QByteArray>> patterns;   // id and text, in their order

    bool isEmpty() const { return song.isEmpty(); }
    bool operator==(const Snapshot& o) const;
    QJsonObject json() const;                           // as Project::toJson()
};

class Snapshots {
public:
    Snapshot take(const Project& p);
    // Not a word to the audio thread before it is all read: the project changes at once
    void restore(Project& p, const Snapshot& s) const;

private:
    struct Known { Pattern pattern; QByteArray text; };
    QHash<int, Known> m_known;      // the patterns as they were last seen
};

} // namespace halfstar
