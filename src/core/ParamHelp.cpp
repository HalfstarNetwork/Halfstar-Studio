#include "ParamHelp.h"

#include <QHash>

namespace halfstar {

QString paramHelp(const QString& full, const QString& group) {
    const QString name = full.section(QStringLiteral(" · "), 0, 0);     // "Decay · pad 3"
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
        // Drums
        { "Drum/Drum", "Which drum it makes. The other knobs start from its natural sound: the middle" },
        { "Follow the keys", "The keys play it higher or lower, in tune: for melodies of kicks, toms or cowbells. Off: every key plays the same drum" },
        { "Colour/Body", "What the body is made of: pure or rich, wood or metal, one hand or many" },
        { "Noise/Noise", "How much breath there is next to the body: the wires of a snare, the air of a hi-hat" },
        { "Variation", "Each hit is a little different from the others, as when a person plays" },
        // SoundFonts
        { "Transpose", "Higher or lower, in semitones: 12 is an octave" },
        { "Velocity", "How much softer the soft notes are. At 0 % every note is as loud" },
        { "Vibrato", "Makes long notes tremble, like a singer or a violin" },
        { "One note at a time", "A new note stops the previous one, for bass lines and leads" },
        // LFO and macros
        { "Shape/LFO", "The way the setting moves" },
        { "Rate/LFO", "How long a cycle lasts, in time with the song" },
        { "Depth/LFO", "How far the setting moves around its value. Below zero, it starts downwards" },
        { "Direction/LFO", "Around the value of the knob, or only above it, or only below it" },
        { "Phase/LFO", "Where in the cycle the song starts" },
        { "Macro", "Moves every setting it is linked to" },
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
        // wavetables and movement
        { "Table", "The family of waves this oscillator goes through" },
        { "Position", "Where it is in the table: the shape of the wave, seen above. Make it move with an LFO or an envelope" },
        { "Level", "How loud this oscillator is" },
        { "Fine", "A hair higher or lower: two oscillators slightly apart sound wider" },
        { "Key follow", "Opens the filter on high notes, so that they stay as bright as the low ones" },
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
        { "Pitch bend", "Slides every note up or down, like the wheel of a keyboard" },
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
        { "Sidechain (track)", "The track that drives this effect. On a bass, choose the kick: the bass makes room for it on every hit" },
        { "Voice (track)", "The track that speaks or sings: its words are heard through this sound" },
        { "Key (track)", "The track that opens the gate. None: the sound opens it by itself" },
        { "Hold", "Stays open this long after the sound falls: stops the gate from fluttering" },
        { "Closed", "What is left when the gate is closed: all the way down for silence, a little for a natural room" },
        { "Listen above", "The gate does not hear what is under this frequency: rumble no longer opens it" },
        { "Bands", "How many slices the sound is cut into: few for an old robot, many to understand every word" },
        { "Formant", "Smaller or bigger mouth: the voice changes size, not note" },
        { "Clarity", "Evens out the sound that is shaped, so that the words stand out" },
        { "Consonants", "Lets the S and T of the voice itself through: words are easier to understand" },
        { "Presence", "The edge of the sound: brings it to the front, or keeps it behind the voice" },
        { "Speaker", "The box the sound comes out of: it matters as much as the amplifier" },
        { "Microphone", "In front of the centre of the speaker, bright, or towards its edge, dark and round" },
        { "Upward", "Brings up the quiet details" },
        { "Amount", "How strong the effect is" },
        { "Curve", "Shape of the movement: soft or sudden" },
        // doubler and utility
        { "Voices", "How many copies sing along" },
        { "Drift", "How much the copies wander, as real singers do" },
        { "Delay", "How late the sound comes back" },
        { "Channels", "What goes to each ear. Mono shows what a phone or a club will play" },
        { "Flip left", "Turns the wave of the left side upside down: gives the bass back when two microphones cancel each other" },
        { "Flip right", "Turns the wave of the right side upside down" },
        { "Rumble filter", "Removes what is too low to be heard and only takes room in the mix" },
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
        { "Choke", "Pads of the same group stop each other, as a closed hi-hat stops an open one" },
        { "Slicing", "Cuts the sound into pieces, one per key" },
        // cleaning and balance
        { "Reduction", "How far the noise is turned down. A little noise that is left sounds more natural than none" },
        { "Sensitivity", "What is taken for noise: higher removes more, lower leaves the voice alone" },
        { "Hum", "The buzz of the mains: 50 Hz in Europe, Asia and Africa, 60 Hz in the Americas" },
        { "Detail", "How narrow a peak must be to be lowered: low looks at wide areas, high at precise whistles" },
        { "Speed/Smooth", "How fast it lets go once the harsh sound has stopped" },
        { "From/Range", "It does nothing under this frequency" },
        { "To/Range", "It does nothing above this frequency" },
        { "Other track", "The track that the bands listen to when they hear the other track: the kick, the voice…" },
        { "A is", "The pitch of the A everybody tunes to: 440 Hz nearly always" },
        { "Mute", "Tune without being heard" },
        { "Amp", "The kind of amplifier: clean, warm or furious" },
        { "Bass", "Level of the low notes" },
        { "Middle", "Level of the middle, where guitars and voices live" },
        { "Treble", "Level of the high notes and of the bite" },
        { "Type", "The character of the effect: try them one after the other" },
        { "Mode", "What it does to the sound" },
        { "Filter", "What it keeps: the low notes, the high ones, or only those around the cutoff" },
        // echoes and places
        { "Left/Echo", "Time between two echoes on the left, in time with the song" },
        { "Right/Echo", "The same on the right: another time makes a rhythm between the two ears" },
        { "Cross", "The echoes go from one ear to the other: all the way up, left then right then left" },
        { "Machine", "What the echoes go through: a warm tape that wavers, a dark pedal, or nothing" },
        { "Age", "How worn the machine is: more grain, less steady" },
        { "Cloud", "Melts the echoes into each other, until they sound like a reverb" },
        { "Duck", "The effect steps back while the sound plays and comes out when it stops: the words stay clear" },
        { "Hold/Output", "Keeps what is ringing for as long as it is on, and lets nothing else in: play over it" },
        { "Place/Place", "The room, the plate or the spring that is heard. Your own: a file of yours, an impulse response" },
        { "Size/Place", "The same place, smaller or bigger" },
        { "Decay/Place", "How long the sound lasts in it: heavy curtains, or bare walls" },
        { "Distance", "Close to the source, clear, or at the back of the room, blurred" },
        { "Brightness/Place", "Soft walls that swallow the high notes, or hard ones that send them back" },
        { "Decay/Space", "How long the tail lasts" },
        { "Shimmer/Shimmer", "How much of the tail climbs at each turn: a hint of light, or an organ of angels" },
        { "Pitch/Shimmer", "Where the tail goes: an octave higher, a fifth, or down to the deep" },
        { "Motion", "Stirs the tail, so that long sounds stay alive" },
        // voices
        { "Pitch/Voice", "Higher or lower, in semitones, with the same singer: 12 is an octave" },
        { "Formant/Voice", "Another singer on the same notes: down for a giant, up for a child" },
        { "Breath/Voice", "From a voice that sings to one that whispers" },
        { "Robot", "The voice stays on one note" },
        { "Robot note", "The note it stays on" },
        { "Second voice", "Another voice that sings along, always as far from the first" },
        { "Third voice", "And one more" },
        { "Choir", "How loud the other voices are" },
        // the speaker that turns
        { "Speed/Rotor", "Change it in the middle of a phrase: the horn speeds up at once, the drum takes its time" },
        { "Slow", "Turns per second when it is slow" },
        { "Fast", "Turns per second when it is fast" },
        { "Weight/Rotor", "How long it takes to speed up and to slow down" },
        { "Horn", "The horn, that turns the high notes, against the drum, that turns the low ones" },
        { "Closeness", "How close the microphones are: closer, it moves more" },
        // every frequency by as many hertz
        { "Way", "Up, down, one on each side, or both at once like a ring modulator" },
        { "Shift", "By how many hertz: under 1 it swirls, around 30 it is out of tune, from 100 on it is a bell" },
        { "Time/Repeats", "Time between two repeats" },
        { "Feedback/Repeats", "What comes back is moved again: each repeat is a step further" },
        { "Tone/Repeats", "Under it the repeats stay clear, above it they are dulled" },
        // a group of drums
        { "Weight/Low", "A low note under each kick. Listen on speakers with bass, or on headphones" },
        { "Tuned to the kick", "The low note is the one your kick ends on. Off: the one you choose" },
        { "Low note", "The note that rings when it is not tuned to the kick" },
        { "Length/Low", "How long the low note rings: short for fast songs" },
        { "Snap", "To the right the attacks come out, to the left they are softened" },
        { "Crunch", "Breaks the high notes: hats and snares that bite" },
        { "Damp", "Takes off what is above: for drums from an old record" },
        { "Glue", "Presses the drums together, so that they breathe as one" },
        // a hand on the fader
        { "Level/Voice", "How loud the voice is kept, when it listens to no other track" },
        { "Silence", "Under this level the fader does not move: breaths and noise are not brought up" },
        { "Most up", "The furthest the fader goes up" },
        { "Most down", "The furthest the fader goes down" },
        { "Speed/Fader", "Time to get there: slow stays natural, fast holds every word" },
        { "Other track/Music", "The music, or a track of it: the voice is kept above it" },
        { "Above it", "How far above the other track" },
        // strings, tubes and bars
        { "Body", "What rings: strings, tubes that sound hollow, or bars of metal" },
        { "Decay/Body", "How long it rings after a hit" },
        { "Brightness/Body", "Felt and wood, or steel" },
        { "Struck at", "Where it is struck: near the end it is thin and nasal, near the middle round and hollow" },
        { "Hits only", "Only the attacks make it ring: right for drums, while voices and pads need all of the sound" },
        { "Key/Notes", "The key of the song. It is set when you add the effect" },
        { "Scale/Notes", "The scale the notes are taken from" },
        { "Notes", "How many notes ring together, and which" },
        { "Step", "The step of the scale the chord is built on: 1 is home. Draw it over time and the chords follow" },
        { "Octave/Notes", "From the deep to the high" },
        { "Glide/Notes", "Time to slide to the next chord" },
        { "Detune/Output", "Each note has two strings: how far they are from being in tune with each other" },
        { "Spread/Output", "How far apart the strings are, from left to right" },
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
    if (group.startsWith(QStringLiteral("Band "))) {    // of an equalizer
        static const QHash<QString, QString> band = {
            { "Type", "What the band does: a bell for one area, a shelf for everything above or below, a cut to remove, a notch for one precise note" },
            { "Freq", "Where it acts: bass on the left, treble on the right" },
            { "Gain", "Louder or quieter in this area. Cuts and notches do not use it" },
            { "Q", "How narrow the band is: high for a precise fix, low for a gentle colour" },
            { "Threshold", "How loud this area must be before the band starts to move" },
            { "Hears", "What makes it move: this sound itself, or the track chosen under Other track" },
            { "Works on", "Both sides, only what is in the middle (voice, kick, bass) or only what is on the sides" },
        };
        return band.value(name.section(QLatin1Char(' '), 0, -2));
    }
    if (group == QStringLiteral("Place") || group == QStringLiteral("Grains") || name == QStringLiteral("Scatter") || name == QStringLiteral("Octaves")) {   // Granular
        static const QHash<QString, QString> grains = {
            { "Position", "Where in the sound the grains are taken. Make it move with an LFO or automation" },
            { "Speed", "How fast it goes through the sound: 0 stands still, 1 is the speed of the sound itself, below 0 goes backwards. The pitch does not change" },
            { "Spray", "How far around the position the grains are taken: a little for a clear sound, a lot for a cloud" },
            { "Grain size", "Length of each grain: short buzzes and crackles, long is smooth" },
            { "Density", "How many grains are heard at once" },
            { "Shape", "How each grain begins and ends" },
            { "Backwards", "How many of the grains are played backwards" },
            { "Scatter", "Each grain is a little higher or lower, by chance" },
            { "Octaves", "Some of the grains jump an octave, most of them up: it shimmers" },
        };
        if (const auto it = grains.find(name); it != grains.end()) return *it;
    }
    if (group == QStringLiteral("Slicer") && name != QStringLiteral("Slicing")) return {};
    if (group.startsWith(QStringLiteral("LFO ")) || group.startsWith(QStringLiteral("Movement "))) {
        static const QHash<QString, QString> move = {
            { "Shape", "The path of the movement" },
            { "Rate", "How long a turn lasts, in time with the song. Free: the Speed knob decides" },
            { "Speed", "Turns per second, when the rate is Free" },
            { "Restart", "Each note starts the movement again. Off: it follows the song" },
            { "From", "What makes it move: an LFO turns round and round, Envelope 2 follows the note, Chance is different on each note" },
            { "To", "What moves" },
            { "Amount", "How far it moves, and which way" },
        };
        return move.value(name.section(QLatin1Char(' '), 0, -2));
    }
    // "Shape/LFO": the same word means something else in this group
    if (const auto it = help.find(name + QLatin1Char('/') + group); it != help.end()) return *it;
    if (const auto it = help.find(name); it != help.end()) return *it;
    // "Tune A" in "Oscillator A", "Speed 2" in "LFO 2": what "Tune" and "Speed" do
    const QString last = name.section(QLatin1Char(' '), -1);
    return !last.isEmpty() && group.endsWith(QLatin1Char(' ') + last) ? help.value(name.chopped(last.size() + 1)) : QString();
}

} // namespace halfstar
