#pragma once
// Drum pads: sixteen sounds on one track, each with its own settings. Pad 1 is on C3 (MIDI 36), in
// the order of General MIDI, so that a pad controller or a drum file plays the right sounds.
#include "Project.h"

namespace halfstar::pads {

constexpr int COUNT = 16;
constexpr int FIRST_KEY = 36;
constexpr int MOST = 8;             // sounds on a pad

inline bool is(const Track& t) { return t.isInstrument() && t.type == InstrumentType::DrumPads; }
inline int keyOf(int pad) { return FIRST_KEY + pad; }
inline int padOf(int key) { const int p = key - FIRST_KEY; return p >= 0 && p < COUNT ? p : -1; }
inline int param(int pad, int which) { return pad * PadP::Count + which; }

QString path(const Track& t, int pad, int which = 0);   // "" when there is none: a pad is empty without its first sound
QString name(const Track& t, int pad);          // "Kick Hard", or "Pad 3"
bool empty(const Track& t);
int firstFree(const Track& t);                  // -1 when they are all taken
// Another sound on a pad: its settings go back to normal, except what belongs to its place
// (volume, pan, choke group). An empty path empties the pad
void setSound(Track& t, int pad, const QString& path);
// Several sounds on one pad: one after the other, by chance, from the softest hit to the hardest, or together
QStringList sounds(const Track& t, int pad);
void setSounds(Track& t, int pad, const QStringList& paths);    // the settings of the pad stay
int pick(const Track& t, int pad);                              // PadMore::Pick
void setPick(Track& t, int pad, int pick);
bool muted(const Track& t, int pad);
bool solo(const Track& t, int pad);
bool silent(const Track& t, int pad);                           // muted, or others are in solo
void setMuted(Track& t, int pad, bool on);
void setSolo(Track& t, int pad, bool on, bool alone);           // alone: the others are not any more
// Exchanges two pads, their settings and the notes that play them
void swap(Project& p, int trackId, int a, int b);

// "kick", "snare", "hat"... from the name of a sound or a track, "" for anything else
QString role(const QString& name);
int padFor(const Track& t, const QString& role);    // the pad that plays this role, -1 when none does

// Kits: the sound packs that have what it takes. Their names, in the order of the packs
struct Kit { QString plugin, name; };
QList<Kit> kits();
void loadKit(Track& t, const QString& plugin);
// The pads filled with these drums, each in its place of General MIDI: the first kick on C3...
struct Drum { QString file, role; };
void fill(Track& t, std::vector<Drum> drums);

} // namespace halfstar::pads
