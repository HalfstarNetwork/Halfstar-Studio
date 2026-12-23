#pragma once
// Audio engine: sequencer, instruments, mixer, recording, export.
#include "Instruments.h"
#include "LiveInput.h"
#include "Loudness.h"
#include "PartOfSound.h"
#include "MachineFeed.h"
#include "TrackMeasure.h"
#include "core/Live.h"
#include "core/NoteEffects.h"
#include "Routing.h"
#include "Scope.h"
#include "LivePeaks.h"
#include "Tape.h"
#include "Workers.h"
#include "core/Project.h"
#include "vst/PluginHost.h"

#include <QObject>
#include <QString>
#include <QThreadPool>
#include <array>
#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <vector>

struct ma_device;

namespace halfstar {

class AudioEngine : public QObject {
    Q_OBJECT
public:
    static constexpr int MAX_BLOCK = 4096;
    static constexpr int SUB_BLOCK = 128;
    static constexpr int MAX_TRACKS = Routing::MAX_SLOTS;   // mixer slots: 0 = master, then the tracks in order

    explicit AudioEngine(Project& project, QObject* parent = nullptr);
    ~AudioEngine() override;

    bool start(QString* error = nullptr);
    // Output device choice (saved in settings under audio/device and audio/buffer)
    static QStringList outputDevices();
    static QStringList inputDevices();      // microphone: audio/input
    int inputCount() const;                 // inputs of the sound card that is chosen, for the menus
    void inputChanged();                    // the setting changed: opens the other one if recording is armed
    bool restart(QString* error = nullptr);
    int bufferSize() const { return m_bufferSize; }
    MachineFeed& machines() { return m_machines; }     // the notes for the machines outside the computer
    double latencyMs() const { return m_sr > 0 ? 1000.0 * m_bufferSize / m_sr : 0.0; }
    // Prepares the engine for offline rendering only (no audio device is opened)
    void prepareOffline(float sampleRate = 48000.f);
    void shutdown();
    void outputStopped();       // by itself: unplugged, turned off... (any thread)
    bool isRunning() const { return m_device != nullptr; }
    float sampleRate() const { return m_sr; }
    QString deviceName() const { return m_deviceName; }
    bool hasInput() const { return m_inputChannels > 0; }

    // Transport: always plays the arrangement; loops the loop section when looping is on
    void play();
    void stop();
    void togglePlay() { isPlaying() ? stop() : play(); }
    bool isPlaying() const { return m_playing.load(); }
    int latencyOfMix() const { auto g = m_project.lock(); return m_routing.departure(0); }      // samples
    double positionTicks() const { return m_position.load(); }
    // The same, to be seen: it glides between two blocks of sound instead of jumping. Main thread
    double shownTicks();
    // The part of the song that a parameter changes now: with plugins that need time, the sound that
    // goes through a fader or an effect is a little behind. The project is locked
    double positionOf(const QString& param) const { return heardAt(param, m_position.load()); }
    void setPosition(double ticks);
    void setMetronome(bool on) { m_metronome = on; }
    bool metronome() const { return m_metronome; }
    // What the metronome sounds like, and when it does (settings metronome/...). Never exported
    struct Click {
        enum Sound { Beep, Wood, Tick, SoundCount };
        int sound = Beep;
        float volume = 0.5f;        // 0..1
        bool halves = false;        // softer clicks between the beats
        bool onlyRecording = false;
        int countIn = 1;            // bars before a recording, 0: none
    };
    void setClick(const Click& c);
    Click click() const;
    void setClickFromSettings();

    // Recording onto audio tracks, several at once: each from its own input (Track::input), or from
    // what the studio plays itself (Track::source). Such a track is not heard while it is recorded.
    // Without a track, one is made for the recording
    void setRecordArmed(bool on, int trackId);
    // Punch in and out (setting recording/punch): the song starts a few bars before the loop section,
    // only the section is recorded, and playing can stop when this is true
    bool punchOver() const { return m_punchOver; }
    bool recordOn(int trackId, bool on);    // one more track, or one less. false: not while recording
    void refreshInputs();                   // a track has another input
    bool canRecord() const;                 // there is a microphone, or none is needed
    bool isRecordedOn(int trackId) const;   // when recording is armed
    std::vector<int> recordTracks() const;
    // What a track is recording now, as far as it goes: since the start, or since the loop came back. Empty: nothing
    std::vector<LivePeaks::Peak> recordedNow(int trackId) const;
    bool heardNothing() const { return m_heardNothing; }     // the last recording of a microphone was silence
    int recordedTracks() const { return int(m_takings.size()); }
    bool recordArmed() const { return m_recordArmed; }
    bool isRecording() const { return m_recording.load(); }
    float inputLevel() const { return m_inputPeak.load(); }
    // The microphone goes through the track it is recorded on, effects included, while recording is armed
    void setMonitoring(bool on) { m_monitoring = on; }
    bool monitoring() const { return m_monitoring; }
    double monitorDelayMs() const;          // from the microphone to the ears
    bool monitorHowled();                   // true once: it was turned off to stop a howl
    QString recordingsDir() const;
    void setRecordingsDir(const QString& d) { m_recordingsDir = d; } // empty = default folder

    // Live playing (keyboard, clicks in the piano roll)
    // played: by somebody, on a keyboard or on pads. It can be recorded; what an editor lets hear is not
    void liveNote(int trackId, int key, float velocity, bool on, bool played = false);
    // What is played while the song is recorded, where it was heard. Ticks of the song; the end goes on
    // counting when the loop starts again. pass: how many times it did
    struct PlayedNote { int track = 0, key = 60; float velocity = 0.8f; double start = 0, end = -1; int pass = 0; };
    std::vector<PlayedNote> takePlayed(bool all);   // those that are over, once. all: the others end now
    void setNotesRecorded(bool always) { m_notesAlways = always; }      // even when recording is not armed
    bool recordsNotes() const { return m_notesArmed; }                  // armed for an instrument, not for a microphone
    bool isPunching() const { return m_punching; }
    // A key that is held strikes again and again, on the grid of the song. ticks: from one to the next, 0: once
    void setNoteRepeat(int ticks);
    int noteRepeat() const { return m_repeatTicks.load(); }
    // How hard the key is held now: that of its next strikes. key -1: every one that is held
    void pressRepeat(int key, float strength);
    void allLiveNotesOff();
    // The wheels of a keyboard, on the track it plays. bend: semitones; modulation: 0..1, a vibrato
    // unless the plugin does something else with it
    void setLiveBend(int trackId, float semitones) { m_wheelTrack = trackId; m_wheelBend = semitones; }
    void setLiveModulation(int trackId, float amount) { m_wheelTrack = trackId; m_wheelModulation = amount; }
    void setLivePressure(int trackId, float amount) { m_wheelTrack = trackId; m_wheelPressure = amount; }     // for plugins that know what to do with it
    // What was just played live on a track, even without recording: the last take, up to a
    // silence of a few seconds. Notes start at tick 0; empty if nothing was played.
    std::vector<Note> capturedNotes(int trackId) const;

    // Share of the available time used by the audio callback (0..1), smoothed
    float cpuLoad() const { return m_cpuLoad.load(); }
    // Cores that share the tracks, at least 1. always: even when there is little to do (tests)
    void setCores(int count, bool always = false);
    void setCoresFromSettings();
    // One bar of clicks before a recording starts
    bool isExporting() const { return m_offline.load(); }
    bool countingIn() const { return m_countIn.load() > 0; }
    // Listens to a sound. A loop can be brought to the tempo and the key of the project (ratio: how
    // much longer it gets); while the song plays, it then falls on the same beats
    void previewSample(const QString& path, double ratio = 1, float semitones = 0, bool inTime = false);
    void setPreviewVolume(float volume) { m_previewVolume = volume; }
    bool isPreviewing() const { return m_previewing; }
    void stopPreview();
    // Plays a note with an instrument that is on no track (Browser presets)
    void previewInstrument(InstrumentType type, const std::vector<float>& params, int key);
    void previewBank(const QString& path);      // the first preset of a SoundFont or an SFZ file, read in the background

    // Call (main thread) after any project change:
    // loads samples, prepares audio clips, creates/destroys plugins.
    void syncRuntime();
    static void pushParams(PluginInstance& plugin, std::vector<float>& sent, const std::vector<float>& values,
                           const std::vector<ParamInfo>& infos);
    static void warmUp(PluginInstance& plugin, const std::vector<float>& params, const std::vector<ParamInfo>& infos);
    static constexpr int kMeterParamId = 9000; // kit::kMeterParamId
    static constexpr int kBendParamId = 9001;  // kit::kBendParamId
    static constexpr int kModulationWheel = 1, kPressure = 128, kPitchWheel = 129;  // controllers, as VST3 numbers them
    // Plugins (main thread)
    PluginInstance* trackPlugin(int trackId);
    PluginInstance* effectPlugin(int uid);
    QString bankError(int trackId) const;   // what is wrong with the SoundFont of a track (main thread)
    // The plugin behind a setting: "tr/<id>/..." or "fx/<track>/<uid>/..."
    PluginInstance* pluginOf(const QString& paramId);
    // What was done in the windows of the plugins since the last time (called by a timer)
    void pollPlugins();
    void storePluginStates();
    // Back to the settings kept for effects that are loaded, by uid
    void restoreEffectStates(const std::map<int, QByteArray>& states); // copies plugin states into the project (before saving)
    // Plugins from elsewhere that are not in the project any more, as they are before syncRuntime() unloads them
    struct PluginState { int id; QString path; QByteArray state; };     // id: of the track or of the effect
    std::vector<PluginState> leavingPlugins();
    QString lastError() const { return m_lastError; }
    void retryPlugins();        // those that could not be opened

    // Metering (track id, MASTER_ID for the master)
    float trackPeak(int trackId, int side) const;
    float effectReduction(int uid) const;
    // The effects of this track are measured while they play (-1: none): how much louder each of them
    // and all of them make it, in decibels. False: nothing was heard yet
    void measureLoudness(int trackId);
    bool effectLoudness(int uid, float* db) const;
    bool chainLoudness(float* db) const;
    // Hear a track without its effects, at the gain that makes it as loud as with them. -1: all as usual.
    // Never in an export
    void playBare(int trackId, float gainDb);
    int bareTrack() const { return m_bare; }
    // Signal of one track for the analyser (mono), the last SCOPE_SIZE samples at most
    static constexpr int SCOPE_SIZE = 8192;
    void setScope(int trackId) { m_scopes[0].watch(trackId); }
    void readScope(float* out, int n) const;
    // Two other tracks that can be looked at in detail, sample by sample (Meters tab)
    // Another track next to the one of the mixer, to see where one covers the other
    Scope& against() { return m_scopes.back(); }
    static constexpr int WATCHED = 2;
    Scope& watched(int i) { return m_scopes[size_t(1 + i)]; }

    // Offline export of the whole song. Non-empty stemsDir => one WAV per track.
    struct ExportOptions {
        QString wavPath, mp3Path, flacPath, stemsDir;
        int bits = 24;             // of the WAV files
        int flacBits = 24;
        int mp3Kbps = 320;
        double tailSeconds = 2.0;
        // The voice of the producer (audio/VoiceTag.h), over a second copy of each file: "Song (tagged).mp3"
        QString voiceTag;
        int tagEvery = 8;           // bars, 0: only at the beginning
        enum class Part { Song, Section, SeamlessSection, Range };
        Part part = Part::Song;     // SeamlessSection: ends as it begins, tails included, to be looped
        // Level of the file (not of the stems): as mixed, the highest peak at -1 dB, or a loudness in LUFS
        enum class Level { AsMixed, Peak, Loudness };
        Level level = Level::AsMixed;
        float lufs = -14.f;
        int from = 0, to = 0;       // Range, in ticks
        // One track only (0: the master), before its fader, to these buffers (freezing, bouncing)
        int track = 0;
        std::vector<float>* trackL = nullptr;
        std::vector<float>* trackR = nullptr;
        // What each track is like after its fader, by its place in the mixer (0: the master, before the level
        // of the file). No file is written
        std::vector<TrackMeasure>* measures = nullptr;
        int onlyClip = 0;           // the other clips of this track are not heard
        struct Played { double tick; bool on; int key; float velocity; };
        std::vector<Played>* played = nullptr;      // the notes that the plugin of this track plays itself
        static QString beside(const QString& path, const QString& suffix);
    };
    // What audio clips of one track give together, with their gains and fades, before the effects of the track
    void renderClips(const std::vector<int>& ids, int from, int to, std::vector<float>& L, std::vector<float>& R);
    struct ExportReport {           // about the exported file
        float lufs = Loudness::SILENCE, truePeak = Loudness::SILENCE;
        float gain = 0.f;           // dB, applied to reach the level
        bool heldByPeaks = false;   // the loudness could not be reached without clipping
    };
    bool exportSong(const ExportOptions& opt, std::function<bool(double)> progress, QString* error, ExportReport* report = nullptr);

    // Loudness of the master since the song was started
    struct LoudnessNow { float shortTerm, integrated, truePeak; };
    LoudnessNow loudness() const { return { m_loudShort.load(), m_loudSong.load(), m_loudPeak.load() }; }

    // Clips launched by hand. The first launch silences the song; stop() and leaveLive() give it back
    struct Launched {
        int clip = 0;           // heard now, 0: nothing
        double from = 0;        // since this tick
        int next = -1;          // waiting: a clip, 0 to stop, -1 for nothing
        double at = 0;          // until this tick
    };
    // what: { track, clip }, clip 0 to stop. They begin on the next multiple of grid ticks (0: at once)
    void launch(const std::vector<std::pair<int, int>>& what, int grid);
    void leaveLive();
    bool isLive() const { return m_liveOn; }
    std::map<int, Launched> launched() const;           // by track
    std::vector<live::Heard> heardLive() const;         // the last time, up to now

    // A finished song heard in place of the mix, to compare them; never in an export. It goes on by
    // itself, whether the song plays or not
    void setReference(SamplePtr s, float lufs, float peak);
    void hearReference(bool on) { m_refOn = on; }
    bool hearsReference() const { return m_refOn; }
    void matchReference(bool on) { m_refMatch = on; }       // as loud as the mix
    bool matchesReference() const { return m_refMatch; }
    float referenceGain() const { return m_refGainShown; }
    double referencePlace() const { return m_refPlace; }    // 0..1
    void setReferencePlace(double place) { m_refGoTo = place; }

    // Called from the audio callbacks
    void audioCallback(float* out, int frames);
    void captureCallback(const float* in, int frames);      // interleaved, as many channels as the sound card has
    void setInputChannels(int channels) { m_inputChannels = channels; }     // 0: no microphone

signals:
    void recordingFinished(int clipId);
    void pluginsHeld(const QStringList& names);     // left closed: the application stopped while they were opened (vst/PluginGuard.h)
    void recordingFailed(const QString& error);     // the file could not be written
    // The sound card went away: another one plays instead (its name), or none (empty)
    void outputLost(const QString& now);
    void outputBack(const QString& name);           // there was none, and there is one again
    void transportChanged();
    // A knob was turned in the window of a plugin. known: it has a knob in the app too
    void pluginEdited(const QString& paramId, bool known, bool done);

private:
    struct SentParam { unsigned id; float value; };
    static void pushExposed(PluginInstance& plugin, std::vector<SentParam>& sent, const std::vector<PluginParam>& params);
    struct InstrumentRT {
        InstrumentType type = InstrumentType::Sampler;
        std::unique_ptr<Instrument> inst;
        std::unique_ptr<PluginInstance> plugin;
        QString pluginPath;
        QString samplePath;
        std::vector<QString> padSamples;    // pads::MOST for each pad
        int bankPreset = 0;
        QString bankError;
        bool native = false;       // native VST3 plugin driven by the project's parameters
        std::vector<float> sent;   // parameter values already sent to the plugin
        std::vector<SentParam> sentExposed;     // the same for plugins from elsewhere
        std::vector<NoteEvent> events;
        bool drums = false;        // no other tuning for them
        int notesFrom = 0;         // a layer: the track whose notes it plays too
        NoteChain notes;           // the note effects of the track
        std::vector<float> bufL, bufR;
        int latency = 0;           // samples
        float sentBend = 0.f, sentModulation = 0.f, sentPressure = 0.f;
        bool outside = false;      // a machine plays its notes
        float machineBend = 0.f, machineModulation = 0.f;
    };
    bool plays(int id, const InstrumentRT& rt, int track) const;
    void sendNote(int track, const NoteEvent& e);      // to its instrument and to its layers
    void applyBend(InstrumentRT& rt, const Track& t);
    void playMachine(InstrumentRT& rt, const Track& t, int slot);
    MachineFeed m_machines;
    double m_soundAt = 0;          // seconds of sound computed for the speakers
    std::atomic<int> m_wheelTrack { 0 };
    std::atomic<float> m_wheelBend { 0.f }, m_wheelModulation { 0.f }, m_wheelPressure { 0.f };
    double m_vibrato = 0;          // place in the vibrato, 0..1
    // How loud a sound is before and after something: to an ear, over the last seconds, without the silences
    struct Compared {
        struct Ear {
            dsp::Biquad cut, bright;
            double power = 0;
            double hear(const float* L, const float* R, int n);
        };
        Ear before, after;
        int64_t heard = 0;
        int turn = -1;
        double passing = 0;
        std::atomic<float> gain { 1000.f };     // decibels between the two; 1000: not known yet
        void enter(const float* L, const float* R, int n, float sr, int now);
        void leave(const float* L, const float* R, int n, float sr);
    };
    struct EffectRT {
        EffectType type = EffectType::EQ;
        std::unique_ptr<PluginInstance> plugin;
        QString pluginPath;
        bool native = false;
        std::vector<float> sent;
        std::vector<SentParam> sentExposed;
        QString file;              // the sound it was given
        int sidechain = -1;        // parameter with the number of the track that drives it
        std::atomic<float> reduction { 0.f };
        int latency = 0;
        Compared loudness;
        PartOfSound part;          // how much of it is heard, and what goes through it
        float trim = -1.f;         // gain after it, now; below 0: not played yet
    };
    Compared m_chain;                           // all the effects of the track that is looked at
    std::atomic<int> m_measured { -1 }, m_measureTurn { 0 }, m_bare { -1 };
    std::atomic<float> m_bareGain { 1.f };
    // Notes of clips being heard, with the tick where they end
    void writeScope(int trackId, const float* L, const float* R, int n);
    std::array<Scope, 1 + WATCHED + 1> m_scopes;
    struct SoundingNote { int track, key, tag; double off; };
    std::vector<SoundingNote> m_sounding;
    struct LiveEvent { int track; int key; float vel; bool on; };

    void renderBlock(float* outL, float* outR, int n, bool realtime);
    void playReference(int n);
    SamplePtr m_ref;
    float m_refLufs = 0, m_refPeak = 1, m_refFade = 0, m_refGain = 1;      // audio thread
    size_t m_refAt = 0;
    std::atomic<bool> m_refOn { false }, m_refMatch { true };
    std::atomic<float> m_refGainShown { 1.f };
    std::atomic<double> m_refPlace { 0 }, m_refGoTo { -1 };
    const TempoMap& tempo();
    TempoMap m_tempo;
    double m_tempoBpm = 120;
    std::vector<TempoPoint> m_tempoPoints;
    std::atomic<bool> m_liveOn { false };
    std::atomic<double> m_liveFrom { 0 };   // the song is heard until then
    double m_liveBack = 0;                  // where the song goes on afterwards
    TempoMap m_liveMap;                     // clips are out of place: one tempo for all
    std::map<int, Launched> m_launched;
    std::vector<live::Heard> m_heard;
    void endLive();
    void renderLaunched(double t0, double t1, int n, double ticksPerSample);
    void renderAudioClip(const Clip& c, double t0, int at, int n, double ticksPerSample);
    const Clip* joint(const Clip& c, bool after) const;    // the clip that goes on with the same sound
    void endMissedNotes(double t0);
    void endSounding(int offset);
    void renderSub(int n, bool realtime);
    int untilTempoChange(int n);
    // A clip that is bounced alone is heard even when it was muted
    bool isPlayed(const Clip& c) const { return m_onlyClip && c.track == m_captureTrack ? c.id == m_onlyClip : !c.muted; }
    void collectEvents(double t0, double t1, int n, double ticksPerSample);
    void addClipEvents(const Clip& clip, const Pattern& pat, double t0, double t1, int n, double ticksPerSample);
    // Adds the audio clips heard from tick t0, for n samples, at a position of the block
    void renderAudioClips(double t0, int at, int n, double ticksPerSample);
    void processMixer(int n);
    void allNotesOff();             // the project is locked
    void silence();                 // nothing rings any more, the tails of the effects neither. The project is locked
    void applyNoteEffects(InstrumentRT& rt, const Track& t, NoteClock clock);
    std::array<NoteChain::Part, 2> m_parts {};      // of the block: two when the song loops in it
    int m_partCount = 0;
    double m_idleTick = 0;          // goes on while the song is stopped
    void resetAllState();
    int slotOf(int trackId) const; // mixer buffer slot

    Project& m_project;
    ma_device* m_device = nullptr;         // output (always open)
    std::atomic<bool> m_closing { false }, m_outputLost { false };
    int m_withoutOutput = 0;               // turns of the timer since there is no output; 0: there is one
    void watchOutput();
    ma_device* m_captureDevice = nullptr;  // microphone (only while recording is armed)
    bool openCapture();
    void closeCapture();
    float m_sr = 48000.f;
    QString m_deviceName;
    int m_bufferSize = 256;
    QString m_recordingsDir;
    QString m_lastError;

    std::atomic<bool> m_playing { false };
    std::atomic<double> m_position { 0.0 };
    // When the last block began, where, and how fast the song goes. An odd number: being written
    std::atomic<unsigned> m_blockCount { 0 };
    std::atomic<double> m_blockAt { 0 }, m_blockTick { 0 }, m_blockRate { 0 }, m_blockLong { 0 };
    double m_glide = -1, m_glideAt = 0;         // shownTicks: the last answer; below 0: the song was stopped
    std::atomic<bool> m_offline { false };
    bool m_exporting = false;              // song export: no looping
    bool m_exportingLoop = false;          // ... but for a section exported as a seamless loop
    Loudness m_loudness;                   // audio thread
    std::atomic<float> m_loudShort { Loudness::SILENCE }, m_loudSong { Loudness::SILENCE }, m_loudPeak { Loudness::SILENCE };
    int m_loudWait = 0;
    float m_loudnessRate = 0;
    unsigned m_pass = 0;                   // times the song or its loop has started: draws the notes with a chance
    int m_loops = 0;                       // times the loop section started again since the song plays: whose turn it is
    double m_cutAt = -1;                   // loop end while collecting the last events before a wrap
    bool m_metronome = false;
    double m_metroPhase = 0, m_metroEnv = 0, m_metroFreq = 1000;
    Click m_click;                         // the project is locked
    dsp::Rng m_clickNoise;
    float m_clickBefore = 0;
    float clickSample();

    std::map<int, std::unique_ptr<InstrumentRT>> m_instruments; // track id -> runtime
    std::map<int, std::unique_ptr<EffectRT>> m_effects;
    // Frozen tracks: the recording, and what keeps a jump (loop, stop) from clicking
    struct FrozenRT { SamplePtr sample; QString path; long long next = -1; float l = 0, r = 0, restL = 0, restR = 0, fade = 1; };
    std::map<int, FrozenRT> m_frozen;      // track id
    void renderFrozen(double t0, int at, int n, double ticksPerSample, bool playing);
    std::map<int, SamplePtr> m_audioClips; // clip id -> ready (stretched) buffer
    unsigned m_syncedVersion = 0;
    float m_runtimeRate = 0;               // sample rate of the instruments and effects that are loaded

    mutable std::mutex m_liveMutex;
    std::vector<LiveEvent> m_live;
    std::vector<std::pair<int, int>> m_liveDown;    // track and key, until the key is let go
    struct LoggedNote { int track, key; float vel; double start, end; }; // seconds; end < 0 while held
    std::vector<LoggedNote> m_log;
    // Where the song was when the last sound was asked for, to know what somebody hears now (m_liveMutex)
    struct {
        double wall = -1, tick = 0, perSecond = 0;      // seconds; ticks
        double before = 0;                              // ticks that are still to be counted
        double loopStart = 0, loopLength = 0;           // 0: no loop
        double late = 0;                                // seconds to the ears
        double from = 0;                                // where the song was started
        int loops = 0;
    } m_clock;
    struct Heard { double tick = 0; int loops = 0; bool early = false; };
    Heard heardNow(double wall) const;
    void setClock();
    double m_ahead = 0;                                 // seconds of sound already made in this callback
    std::vector<PlayedNote> m_played;
    // The keys that are held while notes repeat (m_liveMutex)
    struct Roll {
        int track, key;
        float velocity;
        bool fresh = true;              // was not heard yet
        double next = 0, end = -1;      // samples until it strikes again without a song, until its note ends
    };
    std::vector<Roll> m_rolls;
    std::atomic<int> m_repeatTicks { 0 };
    void rollNotes(int n, double ticksPerSample, bool running);
    std::atomic<bool> m_notesAlways { false }, m_notesArmed { false };
    std::atomic<float> m_cpuLoad { 0.f };
    // The tracks are shared between the cores of the processor, when they are worth it
    Workers m_workers;
    std::array<int, MAX_TRACKS> m_jobs {};
    std::atomic<long long> m_busy { 0 };   // nanoseconds spent on the tracks in this block, all cores together
    float m_heavy = 0;                     // the same as a part of the time there is, smoothed
    bool m_sharing = false, m_alwaysShare = false;
    template <class Job> void share(int count, const Job& job);
    TransportInfo m_transport;             // of the block being rendered
    std::atomic<int> m_countIn { 0 };      // samples left
    void startPreview(const SamplePtr& s, bool inTime);
    SamplePtr m_preview;                    // kept until the next one: nothing is freed on the audio thread
    int m_previewPos = 0, m_previewLeft = 0, m_previewDone = 0;
    bool m_previewInTime = false;           // its place is found when the first block is played
    std::atomic<bool> m_previewing { false };
    std::atomic<float> m_previewVolume { 0.8f };
    std::atomic<unsigned> m_previewAsked { 0 };
    QThreadPool m_previewJobs;              // the stretching of loops, away from the interface
    struct InstrumentPreview {
        InstrumentPreview() { events.reserve(8); }
        std::unique_ptr<PluginInstance> plugin;
        std::unique_ptr<Instrument> instrument;     // or this one, with the settings of the track
        Track track;
        std::array<int, 4> keys { 60, -1, -1, -1 }; // one after the other: a kit lets several drums be heard
        int samples = 0;
        std::vector<NoteEvent> events;
    };
    std::unique_ptr<InstrumentPreview> m_instrumentPreview;
    void renderInstrumentPreview(int n);

    // Mixer slots (0 = master, i + 1 = tracks[i])
    std::vector<std::array<std::vector<float>, 2>> m_bus;      // input of each slot
    std::vector<std::array<std::vector<float>, 2>> m_slotOut;  // post-fader output (sidechain, stems)
    std::array<std::array<std::atomic<float>, 2>, MAX_TRACKS> m_peaks {};

    // Gains of the last block: faders, mutes and sends slide to their new value, without a click
    struct SlotGain {
        static constexpr int SENDS = 8;
        float l = -1.f, r = -1.f, out = -1.f;   // negative: nothing played yet, no slide
        int held = -1;                          // samples, before the effects
        int outWait = -1;                       // samples, as below: from one delay to the next without a click
        std::array<int, SENDS> waits { -1, -1, -1, -1, -1, -1, -1, -1 };
        std::array<float, SENDS> sends {};
        std::array<int, SENDS> targets {};
    };
    std::array<SlotGain, MAX_TRACKS> m_gains {};

    // Plugin delay compensation: the last samples of each slot, read later by what they feed
    static constexpr int HISTORY = 1 << 15;
    Routing m_routing;
    using History = std::array<std::vector<float>, 2>;
    std::vector<History> m_history;                            // empty while nothing is late
    std::map<int, History> m_taps;                             // track id -> before its fader, for the sends taken there
    std::map<int, History> m_waiting;                          // track id -> before its effects, for those that listen to a track that is late
    std::vector<Routing::Ear> m_ears;
    std::vector<int> m_slotTracks;                             // track of each slot
    unsigned m_historyAt = 0;
    void updateRouting(int slotCount);
    void followTracks();
    InstrumentRT* instrumentOf(const Track& t) const;
    EffectRT* effectOf(const EffectSlot& e) const;
    void readDelayed(const History& h, int delay, int n, float* L, float* R) const;
    void remember(History& h, const float* L, const float* R, int n) const;
    int lateness(const QString& param) const;       // samples
    double heardAt(const QString& param, double tick) const;
    double m_since = 0;             // the song plays without a jump since this tick...
    bool m_looped = false;          // ... that the loop came back to
    int recordingDelay() const;     // samples between what is played and what the microphone sends back
    std::vector<float> m_tmpL, m_tmpR;
    float* m_outL = nullptr;
    float* m_outR = nullptr;
    int m_outPos = 0;

    // Recording
    std::atomic<bool> m_recordArmed { false };
    bool m_punching = false;                // the project is locked when it changes
    std::vector<int> m_punchTracks;
    int m_notesTrack = 0;                   // the instrument that recording was armed for
    std::atomic<bool> m_punchOver { false };
    // What a track hears of the sound card. The list changes under the lock of the project and m_recMutex
    struct Taking {
        int track = 0, input = 0, source = 0;       // see Track::input and Track::source
        Tape l, r;
        LivePeaks peaks;
        LiveInput live;
    };
    std::vector<std::unique_ptr<Taking>> m_takings;
    std::atomic<int> m_inputChannels { 0 };
    void setTakings(std::vector<int> tracks);
    bool writeSong(const ExportOptions& opt, const std::vector<float>& L, const std::vector<float>& R, const QString& suffix, QString* error) const;
    int finishTaking(Taking& taking, const QString& name);      // the clip, 0 if there is none
    bool needsMicrophone() const;
    void takeFrom(int source, const float* L, const float* R, int n);   // writes this on the tracks that are recorded from there
    int lateness(const Taking& taking) const;       // samples from where a sound is in the song to where it is in the recording
    bool isTaping(int trackId) const;               // records the studio, now
    std::atomic<bool> m_recording { false };
    bool m_taping = false;                  // this block is recorded, from its first sample
    double m_recordStartTick = 0;
    bool m_heardNothing = false;
    int m_recordFrom = 0, m_recordTo = 0;   // loop section when it began
    std::atomic<int> m_recordWraps { 0 };
    std::mutex m_recMutex;
    std::atomic<float> m_inputPeak { 0.f };
    std::atomic<bool> m_monitoring { false };
    void finishRecording();

    // Per-track capture during stem export (slot order)
    std::vector<TrackMeasure>* m_measures = nullptr;      // measured while an export runs
    std::vector<std::vector<float>>* m_stemCapture = nullptr;
    // Before the fader, when a track is being frozen
    int m_captureTrack = 0;
    int m_onlyClip = 0;                     // the only one heard on m_captureTrack, 0: all of them
    std::vector<ExportOptions::Played>* m_capturePlayed = nullptr;
    std::vector<NoteEvent> m_pluginNotes;
    std::vector<float>* m_captureL = nullptr;
    std::vector<float>* m_captureR = nullptr;
};

} // namespace halfstar
