#include "ClockFollower.h"

#include <algorithm>
#include <cmath>

namespace halfstar {

static constexpr double STILL = 0.25;       // seconds without a move: a count-in, or a sound card that stopped

void ClockFollower::leave(double place, double late, std::vector<Message>& out) {
    // At the beginning, all machines understand Start. Elsewhere, not all of them know how to find a place
    const double step = std::max(0.0, std::ceil(place / STEP - 0.25));      // just after a sixteenth: this one
    m_at = place - late;
    m_waits = true;
    m_running = true;
    m_shift = 0;
    m_begins = m_next = step * STEP;
    if (step > 0) out.push_back({ POSITION, int(step) & 0x3fff });
}

void ClockFollower::advance(double now, bool playing, double place, double late, double bpm, int barTicks, std::vector<Message>& out) {
    if (!m_known) {
        m_known = true;
        m_last = m_idle = now;
        m_heard = place;
        m_moved = now - 1;
    }
    const double elapsed = std::clamp(now - m_last, 0.0, 0.1), rate = std::max(1.0, bpm) * 96 / 60;
    m_last = now;
    const double leap = place - m_heard;
    const double from = leap > 0 && leap < 48 ? m_heard : place;       // where the song was before its first block
    if (leap != 0) { m_heard = place; m_moved = now; }
    const bool goes = playing && now - m_moved < STILL;

    if (!goes) {
        if (m_running) {
            m_running = false;
            out.push_back({ STOP });
            m_idle = now;
        }
        // The clock goes on: machines show the tempo, and their echoes follow it
        const double gap = 60.0 / std::max(1.0, bpm) / 24;
        if (now - m_idle > 0.1) m_idle = now;
        while (m_idle <= now) { out.push_back({ TICK }); m_idle += gap; }
        return;
    }
    if (!m_running) {
        leave(from, late, out);
    } else {
        m_at += elapsed * rate;
        if (const double away = place - late + m_shift - m_at; std::abs(away) > 48) {
            // A jump. A loop of whole bars changes nothing for a machine that counts them
            const double bars = std::round(away / barTicks) * barTicks;
            if (barTicks > 0 && !m_waits && std::abs(away - bars) < 24) {
                m_shift -= bars;
            } else {
                out.push_back({ STOP });
                leave(place, late, out);
            }
        } else {
            m_at += away * std::min(1.0, elapsed * 4);      // slowly: the place comes by leaps, the clock must not
        }
    }
    if (m_waits) {
        if (m_at < m_begins) return;
        m_waits = false;
        out.push_back({ m_begins <= 0 ? START : GO_ON });
    }
    for (; m_next <= m_at; m_next += TICKS) out.push_back({ TICK });
}

} // namespace halfstar
