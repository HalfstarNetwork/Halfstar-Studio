#pragma once
// Drum kits of your own, for the drum pads. In <Music>/Halfstar Studio/Kits, each has a folder with
// its sounds, so that it can be given to somebody. The file is a small project with one track.
#include "Pads.h"

namespace halfstar::ownkits {

QString folder();
QStringList list();                     // names, sorted
bool exists(const QString& name);
// The sounds of the pads and their settings, without the effects of the track
bool save(const Track& t, const QString& name, QString* error);
bool load(const QString& name, Track& into, QString* error);
bool trash(const QString& name);

// A kit made of the drums of a folder and those under it: kicks, snares and hats are known by their
// names, or by the folder they are in. shuffled: other ones each time. false: there is no drum there
bool fromFolder(const QString& folder, Track& into, bool shuffled = false);

// The next sound of the same folder, or the one before, of the same kind when its name tells: a kick
// after a kick. "" when it is alone
QString neighbour(const QString& file, int step);

} // namespace halfstar::ownkits
