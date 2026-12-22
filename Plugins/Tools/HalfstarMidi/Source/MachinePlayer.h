#pragma once
// What is sent to the machines, and when: the notes of the engine wait here for the moment they are
// heard. It only counts: the time is given to it, and the messages are sent by someone else
#include "audio/MachineFeed.h"

#include <cstdint>
#include <map>
#include <vector>

namespace halfstar {

class MachinePlayer {
public:
    struct Target {
        int port = 0;           // any number
        int channel = 0;        // 0..15
        bool operator==(const Target&) const = default;
        auto operator<=>(const Target&) const = default;
    };
    struct Message { int port; uint8_t bytes[3]; };

    // Which machine each track plays. The notes of a track that plays another one, or none, end
    void aim(const std::map<int, Target>& targets, std::vector<Message>& out);
    void take(const MachineEvent& e, std::vector<Message>& out);
    // now: in seconds of sound, like the events
    void advance(double now, std::vector<Message>& out);
    void endAll(std::vector<Message>& out);

private:
    struct Held { int track, key, tag; Target target; };
    void play(const MachineEvent& e, std::vector<Message>& out);
    std::map<int, Target> m_targets;
    std::vector<MachineEvent> m_waiting;    // in the order they are due
    std::vector<Held> m_held;
};

} // namespace halfstar
