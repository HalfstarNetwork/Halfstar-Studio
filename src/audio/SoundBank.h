#pragma once
// Instruments made of recordings: SoundFont (.sf2, .sf3) and SFZ (.sfz) files.
//
// Both kinds of file become the same thing: a list of presets, and for the one that is chosen, zones.
// A zone plays a recording for some keys and velocities, with its own tuning, loop, envelope and filter.
// Read on any thread but the one of the sound; the instrument that plays them is in SoundBankInstrument.h.
#include <QString>
#include <QStringList>
#include <array>
#include <memory>
#include <vector>

namespace halfstar::soundbank {

// A recording, on one side or on both (right is empty when it is mono)
struct Wave {
    std::vector<float> left, right;
    float rate = 44100.f;
    int loopStart = 0, loopEnd = 0;     // written in the file, frames; the loop ends before loopEnd
    int root = -1;                      // key it plays, written in the file; -1: unknown
    int frames() const { return int(left.size()); }
};
using WavePtr = std::shared_ptr<const Wave>;

struct Envelope {
    float delay = 0, attack = 0.001f, hold = 0, decay = 0.001f, release = 0.001f;   // seconds
    float sustain = 1;                  // of the way up: a gain for the volume, a depth for the filter
};

enum class LoopMode { Off, On, UntilRelease };

struct Zone {
    int lowKey = 0, highKey = 127, lowVelocity = 0, highVelocity = 127;
    WavePtr wave;
    int start = 0, end = 0;             // frames
    int loopStart = 0, loopEnd = 0;
    LoopMode loop = LoopMode::Off;
    bool oneShot = false;               // plays to its end, whatever the length of the note
    // Pitch
    int root = 60;
    float tune = 0;                     // cents
    float keyTrack = 100;               // cents per key
    // Volume
    float gain = 1, pan = 0;            // pan: -1..1
    float velocityTrack = 1;            // 1: soft notes are soft, 0: always the same
    Envelope volume;
    float holdPerKey = 0, decayPerKey = 0;  // shorter for high notes: octaves of time per key away from 60
    // Filter (low-pass)
    float cutoff = 0;                   // Hz, 0: none
    float resonance = 0;                // dB
    Envelope modulation;                // moves the filter and the pitch
    float envelopeToCutoff = 0, envelopeToPitch = 0;    // cents
    // Vibrato and tremolo
    float vibratoRate = 0, vibratoDelay = 0, vibratoDepth = 0;          // Hz, seconds, cents
    float wobbleRate = 0, wobbleDelay = 0, wobbleToPitch = 0, wobbleToCutoff = 0, wobbleToVolume = 0; // Hz, s, cents, cents, dB
    // Which of the zones that fit is heard
    int group = 0, cutBy = 0;           // a note of `group` stops the zones that are `cutBy` it; 0: none
    int turns = 1, turn = 1;            // one time out of `turns`, the `turn`th
    float lowChance = 0, highChance = 1;    // drawn once per note
};

struct Preset {
    QString name;
    std::vector<Zone> zones;
};
using PresetPtr = std::shared_ptr<const Preset>;

bool isBank(const QString& path);       // by the name of the file

// Names of the presets of a file, in order; empty: see error. Kept until the file changes
QStringList presets(const QString& path, QString* error = nullptr);
// Reads a preset with its recordings. Kept as long as somebody uses it
PresetPtr load(const QString& path, int preset, QString* error = nullptr);
// Keys that let a preset be heard: the middle of the keyboard, or the first four drums of a kit. -1: none
std::array<int, 4> keysToTry(const Preset& preset);
// The other files that an SFZ file needs
QStringList filesOf(const QString& path);

} // namespace halfstar::soundbank
