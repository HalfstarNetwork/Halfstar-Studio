#pragma once
// What is played on an instrument while the song is recorded (AudioEngine::takePlayed), written in
// the clips: as it was played or tidied up, pass after pass when the song loops
#include "Project.h"

#include <map>
#include <set>
#include <vector>

namespace halfstar {

class NoteRecorder {
public:
    // How the beginning of each note is tidied up (settings recording/noteGrid, noteHalfway)
    struct Timing {
        int grid = TICKS_PER_STEP;      // ticks; 0: as it was played
        bool halfway = false;           // only half of the way to the grid: the feel stays
        int start(double tick) const;
    };
    static Timing timing();
    static void setTiming(const Timing& t);

    struct Played { int track = 0, key = 60; float velocity = 0.8f; double start = 0, end = 0; };
    // Writes notes in the clips that are there, or in new ones. The project is locked. Returns how many
    int write(Project& p, const std::vector<Played>& notes, const Timing& t);
    // Only the loop section is played again: what was there makes room
    int punch(Project& p, const std::vector<Played>& notes, const Timing& t);
    void begin() { m_own.clear(); m_cleared.clear(); }    // a new recording

    // A few times a second, on the main thread. Each pass is one step in the history
    void follow();

private:
    Clip* clipFor(Project& p, int track, int tick);
    void put(Project& p, Clip& c, const Played& n, int start);
    std::map<int, int> m_own;           // the clip made for a track, that goes on as long as somebody plays
    std::set<int> m_cleared;            // tracks whose section made room already
    std::vector<Played> m_waiting;      // it would sound twice if it was written before its place went by
    int m_pass = 0;
    bool m_running = false, m_changed = false, m_punching = false;
};

} // namespace halfstar
