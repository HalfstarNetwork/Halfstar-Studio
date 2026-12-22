#pragma once
// Movements that lead to a part of the song: a filter that opens, the bass that leaves, an echo on the last
// word... Written as automation, on an effect that does nothing the rest of the time
#include "core/Project.h"

#include <vector>

namespace halfstar::moves {

enum class Move { Open, Thin, FadeIn, FadeOut, Throw, Wash, Stop, Count };

// They fill the ticks before each place. ends: the last place is the end of the song, nothing has to come back.
// track: MASTER_ID for everything. The project is locked by the caller. Returns how many were written; 0: see problem
int write(Project& p, Move move, int track, const std::vector<int>& places, int length, bool ends, QString* problem);

// The buses that echoes and reverbs are sent to
bool isOurs(const Track& t);

} // namespace halfstar::moves
