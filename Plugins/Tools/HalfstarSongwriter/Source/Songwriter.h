// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#pragma once
// Songwriting helpers. Everything works in scale degrees, so the result is always in key.
#include "core/Project.h"

#include <random>
#include <vector>

namespace halfstar::songwriter {

// The seven notes of the project's scale (pentatonic and "None" fall back to the scale around them)
struct Key {
    int root = 0;
    std::vector<int> steps;
    Key(int scaleRoot, ScaleType scale, bool minorByDefault);
    int note(int degree, int octaveBase) const; // degree 0 = root; any integer
    int snap(int key) const;                    // nearest note of the scale
    int degreeOf(int key, int octaveBase) const;
};

enum class Comping { Whole, Offbeat, Stabs, Dembow, Amapiano, Gallop, Arp, Push };

struct Progression {
    const char* style;
    const char* name;           // in Roman numerals
    std::vector<int> degrees;   // 1..7, one per bar
    bool seventh;
    bool minor;                 // when the project has no scale
    Comping comping;
};
const std::vector<Progression>& progressions();
std::vector<Note> writeProgression(const Progression& p, int scaleRoot, ScaleType scale);

// Chords found in a set of notes, one per change (at most two per bar)
struct ChordSpan { int start, length, root; std::vector<int> keys; };
std::vector<ChordSpan> findChords(const std::vector<Note>& notes, int lengthTicks);

enum class BassStyle { Trap, Drill, House, Techno, LogDrum, Reggaeton, DrumAndBass, Walking, Synthwave, Count };
QString bassStyleName(BassStyle s);
std::vector<Note> writeBass(BassStyle style, const std::vector<ChordSpan>& chords, const Key& key, unsigned seed);

enum class MelodyStyle { Hook, Bells, Cowbell, Guitar, Lead, Count };
QString melodyStyleName(MelodyStyle s);
std::vector<Note> writeMelody(MelodyStyle style, const std::vector<ChordSpan>& chords, const Key& key, int lengthTicks, unsigned seed);

// Note tools
void strum(std::vector<Note>& notes, int ticksPerNote);
void chop(std::vector<Note>& notes, int gridTicks);
void addOctave(std::vector<Note>& notes, int semitones);
// A second voice, so many notes of the scale higher or lower: 2 is a third, -3 a fourth below
void addVoice(std::vector<Note>& notes, const Key& key, int degrees);
void mirror(std::vector<Note>& notes, const Key& key);
void reverse(std::vector<Note>& notes);
void stretch(std::vector<Note>& notes, double factor);
void velocityRamp(std::vector<Note>& notes, float from, float to);
void fitToScale(std::vector<Note>& notes, const Key& key);

} // namespace halfstar::songwriter
