#pragma once
// The tempo of the song, which may change on the way
#include <vector>

namespace halfstar {

constexpr double MIN_BPM = 20, MAX_BPM = 400;

struct TempoPoint {
    int tick = 0;
    double bpm = 120;
    bool glide = false;         // goes little by little to the tempo of the next one
    bool operator==(const TempoPoint&) const = default;
};

// From places in the song to seconds, and back
class TempoMap {
public:
    // bpm: until the first point. points: sorted
    explicit TempoMap(double bpm = 120, const std::vector<TempoPoint>& points = {});
    bool constant() const { return m_parts.size() == 1; }
    // The same tempo from one place to another
    bool steady(double from, double to) const;
    double bpmAt(double tick) const;
    double secondsAt(double tick) const;        // the song starts at 0
    double tickAt(double seconds) const;
    double secondsBetween(double from, double to) const { return secondsAt(to) - secondsAt(from); }
    // The place reached some seconds later
    double after(double tick, double seconds) const { return tickAt(secondsAt(tick) + seconds); }

private:
    struct Part { double tick, seconds, bpm, slope; };      // slope: BPM gained by tick
    const Part& partAt(double tick) const;
    std::vector<Part> m_parts;
};

} // namespace halfstar
