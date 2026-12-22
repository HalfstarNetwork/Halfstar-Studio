#pragma once
// The other outputs of an instrument, such as the snare of a drum machine: each one is heard on a bus
// of its own (Track::outputOf, Track::outputPair), with its fader and its effects. On drum pads, output 1
// is the first pad.
// Every function expects the project to be locked.
#include "Project.h"

namespace halfstar::outputs {

std::vector<int> of(const Project& p, int track);       // the buses that an instrument fills, in list order
int find(const Project& p, int track, int pair);        // the first one with this output, 0: none
// A bus for an output, after the instrument and the ones it has. 1: the first after the main one. Returns its id
int add(Project& p, int track, int pair, const QString& name);
// Lets go of instruments that no longer exist: what is left is a plain bus
void repair(Project& p);

} // namespace halfstar::outputs
