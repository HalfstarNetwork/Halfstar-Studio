#pragma once
// Two tracks at the same place: which frequencies of one are covered by the other, over the seconds
// where both play. Fed with spectra (SpectrumAnalyser), it says where to make room.
#include "Project.h"

#include <vector>

namespace halfstar {

class Masking {
public:
    // Decibels of each band, as the spectrum shows them; frequencies rise evenly from `low` to `high`
    Masking(int bands, double low, double high);
    void clear();
    // One picture of both. Those where one of them is silent say nothing
    void feed(const std::vector<float>& mine, const std::vector<float>& theirs);
    bool known() const { return m_seen >= 20; }
    float covered(int band) const;              // 0..1
    struct Zone { double hz; float level, much; };      // level of mine there, in decibels, as it is (not tilted)
    std::vector<Zone> zones(int most = 3) const;        // the worst places, from the lowest to the highest

private:
    int m_bands, m_seen = 0;
    double m_low, m_high;
    std::vector<float> m_covered, m_level;
};

// The zones as a Dynamic EQ for the other track: it steps back there while track `number` plays
bool roomFor(const std::vector<Masking::Zone>& zones, int number, EffectSlot& effect);

} // namespace halfstar
