#pragma once
// Data model of a Halfstar Studio project.
//
// Everything is organized in tracks: one track is at the same time a row of the
// step sequencer, a lane of the arrangement and a strip of the mixer. A track
// plays clips; note clips point to a Pattern (their notes), and duplicated
// clips share the same pattern (linked copies) until made unique.
//
// The project is shared between the UI (main thread) and the audio engine:
// every change must be made while holding the lock (Project::lock()).
#include "Params.h"
#include <QByteArray>
#include <QColor>
#include <QDateTime>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include "Tempo.h"
#include "Tuning.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <atomic>
#include <mutex>
#include <vector>

namespace halfstar {

constexpr int PPQ = 96;                       // ticks per beat (quarter note)
constexpr int TICKS_PER_STEP = PPQ / 4;       // one step = sixteenth note
constexpr int TICKS_PER_BAR = PPQ * 4;        // one 4/4 bar; those of the song: Project::meter
constexpr int MAX_TICKS = 1 << 26;            // nearly four days at 120 BPM: sums of several of them still fit
// A time read in a file, which can say anything: not a number is 0
inline int toTicks(double t) { return std::isnan(t) ? 0 : int(std::lround(std::clamp(t, -double(MAX_TICKS), double(MAX_TICKS)))); }

// How the song counts: 4/4, 3/4, 6/8...
struct TimeSignature {
    int beats = 4;
    int unit = 4;               // what a beat is: 4 a quarter note, 8 an eighth note
    int beatTicks() const { return PPQ * 4 / unit; }
    int barTicks() const { return beats * beatTicks(); }
    // 6/8, 9/8 and 12/8 are felt as beats of three eighth notes
    int pulseTicks() const { return unit == 8 && beats > 3 && beats % 3 == 0 ? 3 * beatTicks() : beatTicks(); }
    int roundUp(int ticks) const { return (ticks + barTicks() - 1) / barTicks() * barTicks(); }
    bool valid() const { return (unit == 4 || unit == 8) && beats >= 2 && beats <= 16; }
    QString name() const { return QStringLiteral("%1/%2").arg(beats).arg(unit); }
    bool operator==(const TimeSignature&) const = default;
};

constexpr int MASTER_ID = 0;                  // id of the master strip
constexpr int NO_OUTPUT = -2;                 // output of a track that is not heard, and only drives sidechains
constexpr int MAX_EFFECTS_PER_TRACK = 32;
constexpr int MAX_NOTE_EFFECTS = 8;           // per track

struct Note {
    int start = 0;          // ticks from the start of the pattern
    int length = TICKS_PER_STEP;
    int key = 60;           // MIDI (60 = middle C, shown as "C5")
    float velocity = 0.8f;
    int roll = 1;           // repeats within the note length (hi-hat rolls, triplets)
    bool slide = false;     // glide from the previous note (808, mono synth)
    float chance = 1.f;     // how often it plays: 1 always, 0.5 one time out of two, drawn at each repeat
    bool mute = false;      // it stays but is not heard
    // How it is played, as signs on a score (added up): short, louder, held, in one breath with the next one
    enum Mark { Staccato = 1, Accent = 2, Tenuto = 4, Slur = 8, AllMarks = 15 };
    int marks = 0;
    // When it plays, as the pattern repeats (core/Turns.h): the time `turn` out of `every`, from 1.
    // every 1: always; every 0: only the first time (turn 1), or all the others (turn 2)
    int every = 1, turn = 1;
    float pan = 0.f;        // of this note alone: -1 left, 1 right
    float fine = 0.f;       // and its tuning, in cents, less than a semitone each way
    static constexpr float MAX_FINE = 100.f;
    static constexpr int MAX_EVERY = 64;
    bool operator==(const Note&) const = default;
};

// What an effect works on: the rest of the sound goes beside it, untouched
enum class EffectPart { All, Middle, Sides, Low, High };

struct EffectSlot {
    int uid = 0;
    EffectType type = EffectType::EQ;
    bool bypass = false;
    float trim = 0.f;           // decibels after the effect: as loud as without it (0: as it comes)
    float amount = 1.f;         // 0: the sound without it, 1: only the effect ("fx/<track>/<uid>/amount")
    EffectPart part = EffectPart::All;
    float split = 200.f;        // Hz, where Low and High meet ("fx/<track>/<uid>/split")
    std::vector<float> params;
    std::vector<float> other;   // settings to compare with (A/B), empty: none yet
    bool onB = false;           // which of the two `params` holds
    QString pluginPath;
    QString pluginName;
    QByteArray pluginState;
    std::vector<PluginParam> exposed;   // its settings that have a knob
    QString file;               // the sound given to a plugin that takes one (impulse responses)
    bool finish = false;        // set by "Finish the song", which sets it again the next time (core/Finish.h)
};

// Changes the notes before the instrument hears them (see core/NoteEffects.h)
struct NoteSlot {
    int uid = 0;
    QString type;               // "arpeggiator"... given by a plugin
    bool bypass = false;
    std::vector<float> params;
};

// Send to a bus track (e.g. a shared reverb)
struct Send {
    int target = 0;         // bus track id
    float level = 0.5f;
    bool pre = false;       // taken before the fader and the pan: the fader down, the reverb is still heard
};

enum class TrackKind { Instrument = 0, Audio = 1, Bus = 2 };

// What a drum pad has besides its first sound and its settings (core/Pads.h)
struct PadMore {
    enum Pick { InTurn, ByChance, ByStrength, Together, PickCount };
    QStringList sounds;         // the ones after the first
    int pick = InTurn;          // which of them a hit plays
    bool muted = false, solo = false;       // among the pads of its track
    bool operator==(const PadMore&) const = default;
};

struct Track {
    int id = 0;
    QString name;
    QColor color;
    TrackKind kind = TrackKind::Instrument;
    // Instrument
    InstrumentType type = InstrumentType::Sampler;
    std::vector<float> params;
    QString samplePath;             // sampler; file of a SoundFont
    int bankPreset = 0;             // SoundFont: which of the presets of the file
    std::vector<QString> padSamples; // drum pads (see core/Pads.h)
    std::vector<PadMore> padMore;
    std::vector<float> slicePoints; // sampler slices (fractions 0..1)
    QString pluginPath;             // VST3
    QString pluginName;
    QByteArray pluginState;
    std::vector<PluginParam> exposed;   // its settings that have a knob
    // Mixer
    float volume = 0.8f;            // 0..1 (quadratic fader curve)
    float pan = 0.f;                // -1..1
    float bend = 0.f;               // instruments: pitch bend, in semitones
    float delay = 0.f;              // milliseconds after the others, below 0: before them
    static constexpr float MAX_DELAY = 100.f;
    bool muted = false;
    bool solo = false;
    int output = MASTER_ID;         // master, a bus track id or NO_OUTPUT
    bool group = false;             // a bus shown with the tracks that go through it (core/Groups.h)
    bool folded = false;            // a group whose tracks are hidden
    std::vector<Send> sends;
    std::vector<EffectSlot> effects;
    std::vector<NoteSlot> noteEffects;      // instruments, in the order the notes go through them
    int written = 0;                // instruments: semitones from what is heard to what is written on its score (a clarinet: 2)
    int notesFrom = 0;              // an instrument that also plays the notes of this track (core/Layers.h)
    // A bus filled by an instrument from elsewhere (core/PluginOutputs.h): its track, and which of its outputs,
    // 1 for the first after the main one. 0: a bus as any other
    int outputOf = 0, outputPair = 0;
    // Audio tracks: the input of the sound card it is recorded from. 0: the first two, as they come,
    // n: input n alone, -n: a pair, inputs n and n + 1
    int input = 0;
    // What it is recorded from instead of the sound card, live: a track of the song, by its id, or
    // the song itself, before or after the effects of the master. 0: the sound card
    int source = 0;
    static constexpr int THE_SONG = -1, THE_MASTER = -2;
    // A synth or a drum machine outside the computer, that plays the notes instead of the instrument: its
    // MIDI port, and the channel it listens to, 1..16. Empty: none
    QString machine;
    int machineChannel = 1;
    // Recording played instead of the instrument and the effects (core/Freeze.h), and what it was made from
    QString frozen, frozenKey;
    // Automation lanes shown under the track in the arrangement (parameter ids)
    QStringList automation;

    bool isInstrument() const { return kind == TrackKind::Instrument; }
};

// Notes of a note clip. Shared by linked clips.
struct Pattern {
    int id = 0;
    int length = TICKS_PER_BAR;     // loops inside longer clips
    float swing = 0.f;              // 0..1
    std::vector<Note> notes;
    bool operator==(const Pattern&) const = default;
};
QJsonObject patternToJson(const Pattern& p);
Pattern patternFromJson(const QJsonObject& o);

enum class ClipType { Notes = 0, Audio = 1, Automation = 2 };

struct AutoPoint {
    int tick = 0;           // relative to the clip
    float value = 0.5f;     // normalized
    float curve = 0.f;      // way to the next point: 0 straight, up to -1 (fast then slow) or 1 (slow then fast)
    bool hold = false;      // keeps the value until the next point
};

// A moment of a sound that is heard at a chosen place (see core/Warp.h)
struct WarpPoint {
    double in = 0;          // seconds in the file
    int tick = 0;           // from the beginning of the sound
};

// A note that is sung in a recording, and where it is wanted (see audio/Voice.h)
struct VoiceNote {
    double from = 0, to = 0;    // seconds in the file
    float pitch = 60;           // as it was sung: MIDI key with cents
    float target = 60;
    float steady = 0;           // 0 the vibrato and slides of the singer, 1 none
    bool operator==(const VoiceNote&) const = default;
    bool moved() const { return target != pitch || steady > 0; }
};

// A take that has a file of its own: what a clip becomes when it plays it (core/Takes.h)
struct SungTake {
    QString path;
    int shift = 0;          // ticks: where the passage begins in the file
    bool tempoSync = true;
    double sourceBpm = 0;
    std::vector<VoiceNote> voice;
    std::vector<WarpPoint> warp;
};

struct Clip {
    int id = 0;
    ClipType type = ClipType::Notes;
    int track = 0;          // track id
    int start = 0;          // ticks
    int length = TICKS_PER_BAR;
    int offset = 0;         // ticks skipped at the start of the source
    QString name;           // optional label
    QColor color;           // invalid: the colour of the track
    bool muted = false;
    // Notes
    int patternId = -1;
    int transpose = 0;      // semitones, on top of the (possibly shared) pattern
    // Audio
    QString audioPath;
    bool tempoSync = true;  // stretch to the project tempo
    double sourceBpm = 0;   // original tempo of the loop
    std::vector<VoiceNote> voice;   // sorted; empty: as it was sung
    std::vector<WarpPoint> warp;    // sorted; when it follows the tempo
    float gain = 1.f;       // on top of it, a volume line: `points` below (see core/AudioCuts.h)
    float pitch = 0.f;      // semitones
    int fadeIn = 0, fadeOut = 0; // ticks
    // Recorded over a loop (core/Takes.h): the passes follow each other in the file, takeLength ticks apart
    int takes = 1, take = 0, takeLength = 0;
    // Sung again at the same place: one for each take, wherever they are. Empty: they are all in the file above
    std::vector<SungTake> sung;
    // Automation. Audio clips have points without a parameter: their volume line
    QString paramId;
    std::vector<AutoPoint> points;
};

// Start of a song section (Intro, Verse, Drop...), shown in the arrangement ruler
struct Marker { int tick = 0; QString name; };

// What a mix says about one track, or about the master, and the mixes of the song (core/Mixes.h)
struct MixStrip {
    int track = 0;
    float volume = 0.8f, pan = 0.f;
    bool muted = false;
    std::vector<Send> sends;
    std::vector<EffectSlot> effects;
};
struct Mix {
    int id = 0;
    QString name;
    std::vector<MixStrip> strips;   // of the one being worked on: as it was when it was last left
};

// A line of the words of the song. "[Chorus]" names the part that follows, and an empty line leaves
// a space between two verses
struct LyricLine {
    int id = 0;
    int tick = -1;          // where it begins to be sung; -1: not known yet
    QString text;
    bool heading() const { const QString t = text.trimmed(); return t.size() > 2 && t.startsWith(QLatin1Char('[')) && t.endsWith(QLatin1Char(']')); }
    bool sung() const { return tick >= 0 && !heading() && !text.trimmed().isEmpty(); }
    bool operator==(const LyricLine&) const = default;
};

// One knob that moves several settings, each on its own range (see core/Modulation.h)
constexpr int MACRO_COUNT = 8;
struct MacroTarget {
    QString param;
    float from = 0.f, to = 1.f;     // normalized; the other way round turns the setting backwards
};
struct Macro {
    QString name;                   // empty: "Macro 1"
    float value = 0.f;
    std::vector<MacroTarget> targets;
};

// Moves a setting around its value, in time with the song
struct Lfo {
    static constexpr int SPAN = 960;    // "ticks" of a cycle that is drawn, whatever its length
    int id = 0;
    QString param;
    bool on = true;
    std::vector<float> values;      // see modulation::LfoP
    std::vector<AutoPoint> points;  // the shape drawn by hand, from 0 to SPAN; empty: never drawn
};

// A knob of a MIDI controller that moves a setting
struct MidiLink {
    int channel = 0;                // 0..15
    int control = 0;                // number of the controller (CC); NOTE + key: a key or a pad
    QString param;                  // a setting, or what a pad launches (see core/Live.h)
    static constexpr int NOTE = 128;
    static constexpr int PRESSURE = 256;    // how hard the keys are held down (aftertouch)
    bool isNote() const { return control >= NOTE && control < PRESSURE; }
};

enum class ScaleType { None = 0, Minor, Major, HarmonicMinor, Phrygian, Dorian, MinorPentatonic, Count };
QString scaleName(ScaleType s);
bool noteInScale(int key, int root, ScaleType s);
QString noteName(int key);

// All that a project is made of, but its patterns: they are nearly all of its weight
struct ProjectData {
    QString title = QStringLiteral("Untitled");
    QStringList tags;
    QString notes;
    QDateTime createdAt = QDateTime::currentDateTime();
    double bpm = 120.0;
    std::vector<TempoPoint> tempos; // changes on the way, sorted; bpm: until the first one
    TempoMap tempoMap() const { return TempoMap(bpm, tempos); }
    double tempoAt(double tick) const { return tempoMap().bpmAt(tick); }
    TimeSignature meter;
    int scaleRoot = 0;
    ScaleType scale = ScaleType::None;
    Tuning tuning;                  // of every instrument, but drums
    // Loop section: what the step sequencer shows, and what plays when looping
    int loopStart = 0, loopEnd = TICKS_PER_BAR;
    bool looping = true;
    std::vector<Track> tracks;
    Track master;
    std::vector<Clip> clips;
    std::vector<Marker> markers;    // sorted by tick
    std::vector<LyricLine> lyrics;  // in the order they are written
    std::vector<Mix> mixes;         // to compare; empty: the only one is what the tracks hold
    int mix = 0;                    // the one being worked on
    std::array<Macro, MACRO_COUNT> macros;
    std::vector<Lfo> lfos;
    std::vector<MidiLink> midiLinks;
    int nextId = 1;
    QString reference;              // a finished song to compare the mix with: never a part of the project
};

// A lock that knows how many times its owner took it, and whether the sound waits for it
class ProjectMutex {
public:
    void lock() { m_mutex.lock(); ++m_depth; }
    bool try_lock() { if (!m_mutex.try_lock()) return false; ++m_depth; return true; }
    void unlock() { --m_depth; m_mutex.unlock(); }
    void lockForSound() { m_wanted = true; lock(); m_wanted = false; }
    void letSoundPass();

private:
    std::recursive_mutex m_mutex;
    int m_depth = 0;                    // read by the owner only
    std::atomic<bool> m_wanted { false };
};

class Project : public ProjectData {
public:
    Project();

    using Lock = std::unique_lock<ProjectMutex>;
    Lock lock() const { return Lock(m_mutex); }
    // The audio thread asks for the project a few hundred times per second, and must have it at once.
    // What holds the lock for long to read, as drawing a whole song, calls letSoundPass() between two
    // things it reads: the sound only changes the values that automation moves, and the lists stay as
    // they are (all that adds or removes something is in the thread of the window)
    Lock lockForSound() const { m_mutex.lockForSound(); return Lock(m_mutex, std::adopt_lock); }
    void letSoundPass() const { m_mutex.letSoundPass(); }

    // --- data ---
    std::vector<Pattern> patterns;

    // Parameters moved by automation while the song plays, with the value they rest at. Not a
    // part of the project: toJson() writes the resting values (see core/Automation.h)
    struct Automated { QString param; float resting, last; double tick = 0; int clip = -1, before = -1; };
    std::vector<Automated> automated;
    QStringList heldParams;         // under a hand that writes automation: nothing else moves them

    // Bumped on every structural change (tracks, effects, samples...) so the engine can resync
    unsigned structureVersion = 1;

    // --- helpers ---
    void setTempo(int tick, double bpm);        // of the part of the song that is there
    void addTempo(TempoPoint t);                // instead of the one at this place
    void sortMarkers();             // and drops doubles
    int newId() { return nextId++; }
    // Several people editing the same project take their new ids from different ranges.
    // 0, 0: the whole range, the usual case
    void setIdRange(int first, int last);
    Track* track(int id);           // MASTER_ID gives the master
    const Track* track(int id) const;
    // The sound of a track goes through another one, by outputs and sends: the way back would be a circle
    bool leadsTo(int from, int to) const;
    // Leaves out the outputs that lead nowhere, and the outputs and sends that go round in circles: two people can each make a half of one
    // at the same time. Always the same ones, whatever the order of the tracks
    void cutCircles();
    int trackIndex(int id) const;   // position in `tracks` (-1 for the master / unknown)
    int trackNumber(int id) const { return trackIndex(id) + 1; } // number shown to the user
    Pattern* pattern(int id);
    const Pattern* pattern(int id) const;
    Clip* clip(int id);
    EffectSlot* effect(int trackId, int uid);
    NoteSlot* noteEffect(int trackId, int uid);
    int linkedCount(int patternId) const; // clips using this pattern

    Track& addTrack(TrackKind kind, InstrumentType type, const QString& name);
    void removeTrack(int id);
    void removeSend(int track, int bus);        // with what moves it
    // Puts a track before another one (beforeId 0 = at the end). The sound does not change:
    // buses are mixed in the order of their routing, and sidechains keep their source.
    void moveTrack(int id, int beforeId);
    int insertTrack(int index, const Track& t);  // keeps sidechains; returns the track's id
    // "Kick", then "Kick 2", "Kick 3"... exceptId: the track being renamed
    QString uniqueTrackName(const QString& wanted, int exceptId = -1) const;
    // Note clip on a track (new empty pattern of `length` ticks)
    Clip& addNoteClip(int trackId, int start, int length, int patternLength = 0);
    // Linked copy of a clip at another position
    Clip& duplicateClip(int clipId, int start, bool linked = true);
    void makeUnique(int clipId);    // gives the clip its own copy of the pattern
    // Note clip of a track covering a tick (nullptr if none)
    Clip* noteClipAt(int trackId, int tick);
    void removeClip(int id);
    void removeUnusedPatterns();
    int songLengthTicks() const;    // end of the last clip, rounded up to a bar

    // Forgets the macros, LFOs and controllers of tracks and effects that are gone
    void pruneLinks();
    // Settings of the VST3 plugin at "tr/<track>/v/" or "fx/<track>/<uid>/v/"; nullptr when there is none
    std::vector<PluginParam>* pluginParams(const QString& prefix);
    void removePluginParam(const QString& paramId);     // with its automation, LFOs...
    void dropLinks(const QString& prefix);      // "tr/12/p/": another instrument, other settings
    QString macroName(int n) const;

    void clear();                   // empty project (master with a limiter)

    // baseDir: project folder; paths inside it are stored relative ("./Audio/x.wav")
    QJsonObject toJson(const QString& baseDir = {}) const;
    bool fromJson(const QJsonObject& o, const QString& baseDir = {});
    // The project as it is saved: what automation moves is at the value it rests at. The sound waits
    // only for the copy, so that what takes time (writing, reading) is done on it
    void copyTo(Project& to, bool withPatterns = true) const;
    void adopt(Project& other);     // takes what is in it, at once; the other is left with the old one
    QStringList referencedFiles() const; // samples and audio clips
    void replaceFile(const QString& from, const QString& to);
    bool save(const QString& path, QString* err = nullptr) const;
    bool load(const QString& path, QString* err = nullptr);

    static QColor paletteColor(int i);

private:
    // Runs an edit of the track list; effects designate their sidechain source by track
    // number, which is updated to follow the same track
    template <class F> void editTrackList(F edit);
    bool fromJsonV1(const QJsonObject& o, const QString& baseDir); // projects saved before tracks existed
    void fixNextId();
    QJsonObject write(const QString& baseDir) const;
    int m_firstId = 0, m_lastId = 0;
    mutable ProjectMutex m_mutex;
};

// --- Generic parameter access by text id (automation, knobs) ---
// Formats: "tr/<id>/vol", "tr/<id>/pan", "tr/<id>/bend", "tr/<id>/send/<bus>", "tr/<id>/p/<n>" (instrument), "fx/<trackId>/<uid>/<n>",
// "fx/<trackId>/<uid>/amount", "fx/<trackId>/<uid>/split"
// (track id 0 = master), "nf/<trackId>/<uid>/<n>" (note effect), "macro/0/<n>", "lfo/0/<id>/<n>".
// VST3 plugins from elsewhere: "tr/<id>/v/<id given by the plugin>", "fx/<trackId>/<uid>/v/<...>"
struct ParamRef {
    float* value = nullptr;
    ParamInfo info;
    QString label;
    bool valid() const { return value != nullptr; }
    float norm() const { return value ? info.toNorm(*value) : 0.f; }
    void setNorm(float n) const { if (value) *value = info.toValue(n); }
};
ParamRef resolveParam(Project& p, const QString& id);
ParamInfo volumeInfo();
ParamInfo panInfo();
ParamInfo bendInfo();
ParamInfo amountInfo();     // of any effect
ParamInfo splitInfo();

} // namespace halfstar
