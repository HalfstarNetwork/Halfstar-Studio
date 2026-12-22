#pragma once
// A mix to start from: how loud each track is, what it is, and where its fader goes so that it takes
// the place that such a track usually has. The rest is a matter of taste.
#include "Project.h"

#include <functional>
#include <map>

namespace halfstar::roughmix {

// What a track is in a mix, from its name and its instrument
enum class Role { Voice, Kick, Bass, Kit, Snare, Clap, Hat, Shaker, Percussion, Lead, Keys, Pad, Effect, Other };
Role roleOf(const Track& t);

struct Heard { int track = 0; Role role = Role::Other; float loudness = 0, fader = 0; };    // LUFS after the fader; decibels
// The faders, in decibels, by track. Those that would go too high take the others down with them
std::map<int, float> place(const std::vector<Heard>& tracks);

float faderDb(float volume);                // 0..1, as it is kept in the project, and back
float volumeOf(float db);

// Listens to the whole song faster than it plays, then moves the faders. Tracks that are muted, silent
// or whose volume is automated stay where they are. Returns how many moved, -1 when it was stopped
int apply(const std::function<bool(double)>& progress, QString* error);

} // namespace halfstar::roughmix
