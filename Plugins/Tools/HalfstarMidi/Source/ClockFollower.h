#pragma once
// What a MIDI clock says so that machines keep time with the song: 24 ticks per quarter note, start,
// stop, and where to go on from. It only counts: the time and the place of the song are given to it.
#include <cstdint>
#include <vector>

namespace halfstar {

class ClockFollower {
public:
    static constexpr uint8_t TICK = 0xf8, START = 0xfa, GO_ON = 0xfb, STOP = 0xfc, POSITION = 0xf2;
    static constexpr int TICKS = 4;         // of the song (96 per quarter note), for one of the clock
    static constexpr int STEP = 24;         // positions are counted in sixteenths

    struct Message { uint8_t status; int position = 0; };   // position: sixteenths, with POSITION

    // Called every millisecond or so. seconds: any clock that only goes up. place: ticks of the song,
    // which goes by leaps, one per block of sound, and is heard `late` ticks after. What is to be sent
    // now is added to out
    void advance(double seconds, bool playing, double place, double late, double bpm, int barTicks, std::vector<Message>& out);

private:
    void leave(double place, double late, std::vector<Message>& out);
    bool m_known = false;
    double m_last = 0;          // seconds
    double m_at = 0;            // ticks of the song, smoothed
    double m_heard = 0;         // the last place that was given
    double m_moved = 0;         // when it changed
    bool m_running = false;     // the machines were told to start
    bool m_waits = false;       // ... and wait for the next sixteenth
    double m_begins = 0;
    double m_next = 0;          // tick of the song of the next clock
    double m_idle = 0;          // seconds, of the next clock while the song is stopped
    double m_shift = 0;         // bars that a loop went back: for the machines, time goes on
};

} // namespace halfstar
