#pragma once
// Notes that wait for their turn: one time out of two, the last of four, only the first time...
#include "Project.h"

#include <vector>

namespace halfstar::turns {

// Times are counted from 0
inline bool plays(const Note& n, int time) { return n.every == 1 || (n.every ? time % n.every == n.turn - 1 : (time == 0) == (n.turn == 1)); }

// The choices that are offered, "always" first
struct Turn {
    int every, turn;
    bool operator==(const Turn&) const = default;
};
const std::vector<Turn>& all();
int indexOf(const Note& n);             // in this list, 0 when it is not there
void set(Note& n, const Turn& t);
QString shortName(int every, int turn);         // "2:4", "1st", empty when it always plays
QString name(int every, int turn);              // "The 2nd time out of 4"

// How many times the pattern of a clip was heard before this repeat of it (rep). Linked copies that touch
// each other count together, as if there was one long clip; loops: how many times the section has started again
int timesBefore(const Project& p, const Clip& c, int rep, int loops);

} // namespace halfstar::turns
