#pragma once
// Macros and LFOs: settings that move together, or by themselves in time with the song.
//
// They share the way of automation (core/Automation.h): while the song plays, the parameters
// they move are listed in Project::automated with the value they rest at, and get it back when
// the song stops. A macro moved by hand writes the settings it is linked to, once and for all.
#include "Project.h"

namespace halfstar::modulation {

// Ids of these settings, like those of tracks and effects (see resolveParam)
QString macroParam(int macro);                  // "macro/0/<n>": its lane is with those of the master
QString lfoParam(int lfoId, int index);         // "lfo/0/<id>/<index>"
int macroOf(const QString& paramId);            // -1 when it is not a macro

namespace LfoP { enum { Shape, Rate, Depth, Phase, Count }; }
enum class LfoShape { Sine, Triangle, RampUp, RampDown, Square, Random, Drift, Count };
const std::vector<ParamInfo>& lfoParams();
const std::vector<ParamInfo>& macroParams();
double cycleTicks(int rate);                    // length of a cycle, for a value of LfoP::Rate
// -1..1 at a tick of the song. Random shapes give the same movement each time the song plays
float lfoValue(const Lfo& lfo, double tick);

// --- Edits ---
// Sets a parameter by hand; a macro takes along what it is linked to
void setValue(Project& p, const QString& paramId, float value);
bool canLink(const QString& paramId);           // to a macro
bool canMove(const QString& paramId);           // with an LFO
// Links a setting to a macro. Nothing jumps: the first one gives its position to the macro, the
// others get a range that goes through their value when there is room for it
bool link(Project& p, int macro, const QString& paramId);
void unlink(Project& p, int macro, const QString& paramId);
int addLfo(Project& p, const QString& paramId); // its id, 0 when this setting cannot move
void removeLfo(Project& p, int lfoId);
// The LFOs and macros of the settings that begin with `from` also move those of `to`
void copyLinks(Project& p, const QString& from, const QString& to);

// --- While the song plays, called by automation::apply() ---
// entry(param): place of the parameter in Project::automated, added when needed; -1 when it is gone
using Entry = std::function<int(const QString&)>;
void apply(Project& p, double tick, const Entry& entry);

} // namespace halfstar::modulation
