#include "ParamHelp.h"

#include <QHash>

namespace halfstar {

QString paramHelp(const QString& name, const QString& group) {
    static const QHash<QString, QString> help = {
        // mixing
        { "Volume", "How loud it is" },
        { "Pan", "Left or right in the headphones" },
        { "Mix", "How much of the effect you hear: 0 % is the original sound alone" },
        { "Output", "Volume after the effect" },
        { "Makeup", "Gives back the volume that the compressor takes away" },
        { "Gain", "Volume, in decibels" },
        { "Width", "From mono to very wide in stereo" },
        { "Mono below", "Keeps the bass in the centre under this frequency, so it hits everywhere" },
        // envelope
        { "Attack", "Time to reach full volume: short for a punchy start, long to swell in" },
        { "Decay", "Time to fall after the start of the note" },
        { "Sustain", "Level kept while the note is held" },
        { "Release", "Time to fade out after the note ends" },
        { "F. attack", "Time for the filter to open" },
        { "F. decay", "Time for the filter to close again" },
        { "F. sustain", "How open the filter stays while the note is held" },
        { "F. release", "Time for the filter to close after the note ends" },
        { "Env amount", "How far the envelope opens the filter" },
        { "Env decay", "How fast the envelope falls" },
        // filter and tone
        { "Cutoff", "Frequencies above this are removed: lower is darker, higher is brighter" },
        { "Resonance", "Makes the frequencies around the cutoff whistle" },
        { "Tone", "From dark to bright" },
        { "Brightness", "From dark to bright" },
        { "Low cut", "Removes the bass under this frequency, to keep the mix clean" },
        { "High cut", "Removes the highs above this frequency" },
        { "Low", "Level of the bass" },
        { "Mid", "Level of the middle of the sound: voices, snares, guitars" },
        { "High", "Level of the highs: hats, air, detail" },
        { "Low freq", "Where the bass control acts" },
        { "Mid freq", "Where the middle control acts" },
        { "High freq", "Where the highs control acts" },
        { "Mid Q", "How narrow the middle control is" },
        { "Low split", "Where the low band ends" },
        { "High split", "Where the high band starts" },
        { "Damping", "How fast the highs die away in the room" },
        { "Smooth", "Softens the edges" },
        { "Soften", "Takes the harshness out of the highs" },
        // pitch
        { "Pitch", "Moves the sound up or down, in semitones" },
        { "Tune", "Moves the sound up or down" },
        { "Fine tune", "Very small changes of pitch, to match another sound" },
        { "Octave", "Moves the sound by whole octaves" },
        { "Detune", "Shifts the voices slightly against each other: thicker, wider" },
        { "Unison", "Number of voices that play the same note together: more is bigger" },
        { "Spread", "How far apart the voices are in stereo" },
        { "Glide", "Time to slide from one note to the next" },
        { "Glide mode", "When notes slide into each other" },
        { "Pitch drop", "How far the pitch falls at the start of the note: the punch of an 808" },
        { "Drop time", "How long that fall takes" },
        { "Root note", "The key that plays the sound at its original pitch" },
        { "Lowest note", "Notes below this one are moved up" },
        { "Octave layer", "Adds the same note one octave away" },
        { "Mono", "One note at a time, as on a bass" },
        // oscillators
        { "Osc 1", "Shape of the first oscillator" },
        { "Osc 2", "Shape of the second oscillator" },
        { "Osc 2 tune", "Pitch of the second oscillator against the first" },
        { "Osc 2 mix", "Volume of the second oscillator" },
        { "Sub", "Adds a deep note one octave below" },
        { "Noise", "Adds breath or hiss" },
        { "Shape", "Changes the character of the sound" },
        { "Morph", "Moves smoothly between variations of the sound" },
        { "Model", "Kind of sound this instrument makes" },
        { "Algorithm", "How the operators act on each other: from pure to metallic" },
        { "Instrument", "The recording that plays" },
        { "Click", "The hit at the very start of the note" },
        { "Punch", "How hard the start hits" },
        { "Punch time", "How long the punch lasts" },
        { "Dynamics", "How much playing softer or louder changes the sound" },
        // movement
        { "Rate", "Speed of the movement" },
        { "Depth", "How strong the movement is" },
        { "LFO rate", "Speed of the automatic movement" },
        { "LFO > shape", "How much that movement changes the shape" },
        { "Env > shape", "How much the envelope changes the shape" },
        { "Env > morph", "How much the envelope changes the morph" },
        { "Wobble", "How strong the wobble of the bass is" },
        { "Wobble rate", "Speed of the wobble" },
        { "Wobble depth", "How strong the wobble is" },
        { "Flutter", "The unsteady pitch of a worn tape" },
        // dynamics
        { "Threshold", "Level above which it starts to act: lower acts more" },
        { "Ratio", "How hard loud sounds are held back" },
        { "Ceiling", "The loudest level allowed out" },
        { "Sidechain (track)", "Number of the track that makes this one duck, usually the kick" },
        { "Upward", "Brings up the quiet details" },
        { "Amount", "How strong the effect is" },
        { "Curve", "Shape of the movement: soft or sudden" },
        // space and time
        { "Size", "From a small room to a cathedral" },
        { "Pre-delay", "Silence before the reverb: keeps the voice in front" },
        { "Freeze", "Holds the sound forever" },
        { "Time", "Length of the effect, in time with the song" },
        { "Feedback", "How many times it repeats" },
        { "Ping-pong", "The echoes jump from left to right" },
        { "Length", "How long it lasts" },
        { "Offset", "Moves it earlier or later" },
        { "Pattern", "The rhythm it follows" },
        { "Slice", "Length of the piece that repeats" },
        { "Fade", "Softens the start and end of each piece" },
        { "Sync", "Follows the tempo of the song. Free: the speed is the one of Rate" },
        { "Centre", "Where the sweep happens: low is deep, high is airy" },
        { "Stereo", "How differently the left and the right move" },
        { "Auto-pan", "Moves the sound from left to right instead of up and down" },
        { "Range", "The most it can turn down" },
        { "Listen", "Hear only the part it works on, to find the right frequency" },
        { "Frequency", "Where it starts to act" },
        { "Speed", "How long an attack lasts: short for drums, longer for keys and guitars" },
        // grit
        { "Drive", "Pushes the sound until it distorts: warm, then dirty" },
        { "Bits", "Fewer bits, more grain: the sound of an old sampler" },
        { "Hard", "Harsher distortion" },
        { "Head bump", "The round bass of a tape machine" },
        // sampler
        { "One-shot", "Plays the whole sound, however short the note is" },
        { "Reverse", "Plays the sound backwards" },
        { "Cut itself", "A new hit stops the previous one, as on a real hi-hat" },
        { "Start", "Skips the beginning of the sound" },
        { "End", "Stops the sound before its end" },
        { "Loop", "Keeps the sound going for as long as the note is held: makes a pad or an organ of a short sound" },
        { "Loop start", "Where the sound comes back to when it reaches its end" },
        { "Crossfade", "Melts the end of the loop into its start, so that it is not heard. Needs some sound before the start of the loop" },
        { "Slicing", "Cuts the sound into pieces, one per key" },
        // vocals
        { "Retune speed", "Fast for the robotic effect, slow to stay natural" },
        { "Key", "The key of the song" },
        { "Scale", "The notes the voice can land on" },
    };
    if (group == QStringLiteral("Transient")) {
        if (name == QStringLiteral("Attack")) return QStringLiteral("More or less punch at the start of each hit");
        if (name == QStringLiteral("Sustain")) return QStringLiteral("More or less body and room after each hit");
    }
    if (name.startsWith(QStringLiteral("Ratio ")) && name.size() == 7) return QStringLiteral("Pitch of this operator against the note: whole numbers are musical, others are metallic");
    if (name.startsWith(QStringLiteral("Level ")) && name.size() == 7) return QStringLiteral("How loud this operator is, or how much it colours the next one");
    if (name.startsWith(QStringLiteral("Decay ")) && name.size() == 7) return QStringLiteral("How fast this operator dies away");
    if (group == QStringLiteral("Slicer") && name != QStringLiteral("Slicing")) return {};
    return help.value(name);
}

} // namespace halfstar
