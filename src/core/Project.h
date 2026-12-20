#pragma once
// Data model of a Halfstar Studio project.
// The project is shared between the UI (main thread) and the audio engine:
// every change must be made while holding the lock (Project::lock()).
#include "Params.h"
#include <QByteArray>
#include <QColor>
#include <QDateTime>
#include <QStringList>
#include <QJsonObject>
#include <QString>
#include <map>
#include <mutex>
#include <vector>

namespace halfstar {

constexpr int PPQ = 96;                       // ticks per beat (quarter note)
constexpr int TICKS_PER_STEP = PPQ / 4;       // one step = sixteenth note
constexpr int TICKS_PER_BAR = PPQ * 4;        // one 4/4 bar
constexpr int MASTER_TRACK = 0;
constexpr int DEFAULT_INSERT_TRACKS = 16;
constexpr int MAX_EFFECTS_PER_TRACK = 8;

struct Note {
    int start = 0;          // ticks from the start of the pattern
    int length = TICKS_PER_STEP;
    int key = 60;           // MIDI (60 = middle C, shown as "C5")
    float velocity = 0.8f;
    int roll = 1;           // repeats within the note length (hi-hat rolls, triplets)
    bool slide = false;     // glide from the previous note (808, mono synth)
};

struct Channel {
    int id = 0;
    QString name;
    InstrumentType type = InstrumentType::Sampler;
    QColor color;
    int mixerTrack = 1;
    float volume = 0.8f;    // 0..1 (quadratic fader curve)
    float pan = 0.f;        // -1..1
    bool muted = false;
    std::vector<float> params;
    QString samplePath;     // sampler
    std::vector<float> slicePoints; // slice start points (fractions 0..1)
    QString pluginPath;     // VST3
    QString pluginName;
    QByteArray pluginState;
};

struct Pattern {
    int id = 0;
    QString name;
    QColor color;
    int lengthSteps = 16;
    float swing = 0.f;      // 0..1
    std::map<int, std::vector<Note>> notes; // channel id -> notes
    int lengthTicks() const { return lengthSteps * TICKS_PER_STEP; }
};

enum class ClipType { Pattern = 0, Audio = 1, Automation = 2 };

struct AutoPoint { int tick = 0; float value = 0.5f; }; // tick relative to the clip, normalized value

struct Clip {
    int id = 0;
    ClipType type = ClipType::Pattern;
    int lane = 0;
    int start = 0;          // ticks
    int length = TICKS_PER_BAR;
    int offset = 0;         // ticks skipped at the start of the source
    // Pattern
    int patternId = -1;
    // Audio
    QString audioPath;
    bool tempoSync = true;  // stretch to the project tempo
    double sourceBpm = 0;   // original tempo of the loop
    float gain = 1.f;
    float pitch = 0.f;      // semitones
    // Automation
    QString paramId;
    QString paramName;
    std::vector<AutoPoint> points;
};

struct Lane {
    QString name;
    QColor color;
    int mixerTrack = 0;     // destination of audio clips (0 = master)
    bool muted = false;
};

struct EffectSlot {
    int uid = 0;
    EffectType type = EffectType::EQ;
    bool bypass = false;
    std::vector<float> params;
    QString pluginPath;
    QString pluginName;
    QByteArray pluginState;
};

struct MixerTrack {
    QString name;
    QColor color;
    float volume = 0.8f;
    float pan = 0.f;
    bool muted = false;
    bool solo = false;
    int output = MASTER_TRACK;
    std::vector<EffectSlot> effects;
};

enum class TemplateStyle { Trap = 0, Drill, BoomBap, Afro, Empty, Count };
QString templateName(TemplateStyle t);
QString templateDescription(TemplateStyle t);

enum class ScaleType { None = 0, Minor, Major, HarmonicMinor, Phrygian, Dorian, MinorPentatonic, Count };
QString scaleName(ScaleType s);
bool noteInScale(int key, int root, ScaleType s);
QString noteName(int key);

class Project {
public:
    Project();

    std::unique_lock<std::recursive_mutex> lock() const { return std::unique_lock(m_mutex); }

    // --- data ---
    QString title = QStringLiteral("Untitled");
    QStringList tags;
    QString notes;
    QDateTime createdAt = QDateTime::currentDateTime();
    double bpm = 140.0;
    bool songMode = false;
    int scaleRoot = 9;              // A
    ScaleType scale = ScaleType::Minor;
    int loopStart = 0, loopEnd = 0; // song-mode loop (0/0 = disabled)
    std::vector<Channel> channels;
    std::vector<Pattern> patterns;
    std::vector<Lane> lanes;
    std::vector<Clip> clips;
    std::vector<MixerTrack> mixer;
    int nextId = 1;

    // Bumped on every structural change (channels, effects...) so the engine can resync
    unsigned structureVersion = 1;

    // --- helpers ---
    int newId() { return nextId++; }
    Channel* channel(int id);
    const Channel* channel(int id) const;
    int channelIndex(int id) const;
    Pattern* pattern(int id);
    Clip* clip(int id);
    EffectSlot* effect(int track, int uid);

    Channel& addChannel(InstrumentType type, const QString& name);
    void removeChannel(int id);
    Pattern& addPattern();
    int songLengthTicks() const;   // end of the last clip, rounded up to a bar
    int firstFreeMixerTrack() const;

    void clear();                  // empty project (master + tracks)
    void setupTemplate(const QString& kitDir, TemplateStyle style = TemplateStyle::Trap); // ready-to-play starter

    // baseDir: project folder; paths inside it are stored relative ("./Audio/x.wav")
    QJsonObject toJson(const QString& baseDir = {}) const;
    bool fromJson(const QJsonObject& o, const QString& baseDir = {});
    // Every external file the project uses (samples, audio clips)
    QStringList referencedFiles() const;
    // Rewrites every reference to `from` into `to`
    void replaceFile(const QString& from, const QString& to);
    bool save(const QString& path, QString* err = nullptr) const;
    bool load(const QString& path, QString* err = nullptr);

    static QColor paletteColor(int i);

private:
    mutable std::recursive_mutex m_mutex;
};

// --- Generic parameter access by text id (automation, knobs) ---
// Formats: "ch/<id>/vol", "ch/<id>/pan", "ch/<id>/p/<n>", "mx/<track>/vol",
//          "mx/<track>/pan", "fx/<track>/<uid>/<n>"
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

} // namespace halfstar
