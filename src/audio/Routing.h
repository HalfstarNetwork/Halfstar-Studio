#pragma once
// How the signal travels in the mixer: the order in which the slots are mixed, what solo lets
// through, and the delay that keeps every path in time (plugin delay compensation).
//
// Slots: 0 = master, i + 1 = tracks[i]. Computed before each block, without allocating.
#include "core/Project.h"
#include <array>
#include <vector>

namespace halfstar {

class Routing {
public:
    static constexpr int MAX_SLOTS = 256;

    // An effect that listens to another track: `ahead` is what the plugins before it add in its own track
    struct Ear { int from = 0, to = 0, ahead = 0; };
    static constexpr int BLOCK = 128;       // the most that is mixed at once

    // latency: samples added by the plugins of each slot, `count` slots. shift: samples each one is
    // wanted after the others, below 0 before them. An effect that listens to a track that is late waits
    // for it, with all its track, when `canWait`
    void update(const Project& project, const std::array<int, MAX_SLOTS>& latency, const std::array<int, MAX_SLOTS>& shift, const std::vector<Ear>& ears,
                const std::array<bool, MAX_SLOTS>& canWait, int count);

    int maxRank() const { return m_maxRank; }
    int rank(int slot) const { return m_rank[size_t(slot)]; }           // buses come after what feeds them
    int output(int slot) const { return m_output[size_t(slot)]; }       // slot the track goes to, -1: nowhere
    bool muted(int slot) const { return m_muted[size_t(slot)]; }        // by itself, or with the instrument it is an output of
    // The source is mixed before what listens to it. Otherwise its last block is the one before
    bool ready(int from, int to) const { return to == 0 || rank(from) < rank(to) || (rank(from) == rank(to) && from < to); }
    int held(int slot) const { return rank(slot) == 0 && slot > 0 ? m_arrival[size_t(slot)] : 0; }     // samples its input waits, for what it listens to
    // A send or an output to this slot can be heard (false: silenced by a solo elsewhere)
    bool open(int from, int to) const;
    // A signal from `from` waits this long to arrive in `to` together with the others
    int delay(int from, int to) const { return std::max(0, m_arrival[size_t(to)] - departure(from)); }
    int arrival(int slot) const { return m_arrival[size_t(slot)]; }     // delay of the input of a slot
    // How late a slot is on where it should be: one that is wanted later is ahead, and waits like the others
    int departure(int slot) const { return passed(slot) - m_shift[size_t(slot)]; }
    int passed(int slot) const { return m_arrival[size_t(slot)] + m_latency[size_t(slot)]; }    // delay of its sound itself

    // Slot of a send, or -1 when it leads nowhere (missing bus, loop in the routing)
    int sendSlot(const Project& project, int from, const Send& send) const;

private:
    std::array<int, MAX_SLOTS> m_rank {}, m_output {}, m_latency {}, m_shift {}, m_arrival {};
    std::array<bool, MAX_SLOTS> m_solo {}, m_fromSolo {}, m_toSolo {}, m_muted {};
    bool m_anySolo = false;
    int m_maxRank = 0;
};

} // namespace halfstar
