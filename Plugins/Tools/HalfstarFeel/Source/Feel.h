#pragma once
// How something is played: for each step of one or two bars, how late or early it is and how loud.
// Taken from hits (of a recording, of notes), and given to the notes of a pattern
#include "core/Project.h"

#include <vector>

namespace halfstar {
struct Sample;
}

namespace halfstar::feel {

struct Hit {
    double tick = 0;            // in the song
    float loud = 1;
};

struct Feel {
    QString name;
    std::vector<float> late;    // ticks for each step, negative: early
    std::vector<float> loud;    // 1: as loud as the average
    int steps() const { return int(late.size()); }
};

// Those that come with the plugin
const std::vector<Feel>& known();

// What is in hits that repeat every bar, or every two bars when they last that long. Steps where
// nothing is played do as those that are like them. No step when there are too few hits to tell
Feel fromHits(const std::vector<Hit>& hits, int from, int length, int barTicks);

// What a clip of a recording plays: when each hit begins, and how loud it is
std::vector<Hit> hitsOf(const Clip& c, const Sample& sound, double projectBpm);
// What a track plays between two ticks, swing included
std::vector<Hit> hitsOf(const Project& p, int track, int from, int to);

// timing, accents: 0 as it is, 1 all the way. at: the place in the song of the beginning of the pattern
void apply(Pattern& pattern, int at, const Feel& feel, float timing, float accents);

// Feels kept by the user, in a file
std::vector<Feel> load(const QString& path);
bool save(const QString& path, const std::vector<Feel>& feels);

} // namespace halfstar::feel
