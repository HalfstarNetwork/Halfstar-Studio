#pragma once
// What an engineer would notice first in a mix, in plain words, each with what repairs it
#include "RoughMix.h"
#include "audio/TrackMeasure.h"

#include <functional>
#include <vector>

namespace halfstar::mixcheck {

struct Finding {
    enum Kind { Clips, TooLoud, WideLow, Buried, Leans, Rumble, Unheard } kind;
    int track = 0;                  // 0: the master
    QString title, text, fix;       // fix: what the button says, empty: nothing to press
    float amount = 0;               // decibels
};

// One track as it was heard
struct Heard { int id = 0; QString name; roughmix::Role role = roughmix::Role::Other; float pan = 0; bool plays = true, bus = false; TrackMeasure sound; };
// tracks: the first one is the master
std::vector<Finding> look(const std::vector<Heard>& tracks, bool limited);

// Listens to the whole song. False when it was stopped
bool run(const std::function<bool(double)>& progress, std::vector<Finding>& out, QString* error);
// Presses the button: true when the project changed. The project is locked by it
bool repair(const Finding& f);

} // namespace halfstar::mixcheck
