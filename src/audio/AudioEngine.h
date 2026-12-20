#pragma once
// Audio engine: sequencer, instruments, mixer, recording, export.
#include "Instruments.h"
#include "core/Project.h"
#include "vst/PluginHost.h"

#include <QObject>
#include <QString>
#include <array>
#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <vector>

struct ma_device;

namespace halfstar {

// Pattern played in Pattern mode (set by the UI)
extern std::atomic<int> g_currentPatternId;

class AudioEngine : public QObject {
    Q_OBJECT
public:
    static constexpr int MAX_BLOCK = 4096;
    static constexpr int SUB_BLOCK = 128;
    static constexpr int MAX_TRACKS = 64;

    explicit AudioEngine(Project& project, QObject* parent = nullptr);
    ~AudioEngine() override;

    bool start(QString* error = nullptr);
    // Output device choice (saved in settings under audio/device and audio/buffer)
    static QStringList outputDevices();
    bool restart(QString* error = nullptr);
    int bufferSize() const { return m_bufferSize; }
    double latencyMs() const { return m_sr > 0 ? 1000.0 * m_bufferSize / m_sr : 0.0; }
    // Prepares the engine for offline rendering only (no audio device is opened)
    void prepareOffline(float sampleRate = 48000.f);
    void shutdown();
    bool isRunning() const { return m_device != nullptr; }
    float sampleRate() const { return m_sr; }
    QString deviceName() const { return m_deviceName; }
    bool hasInput() const { return m_captureDevice != nullptr; }

    // Transport
    void play();
    void stop();
    void togglePlay() { isPlaying() ? stop() : play(); }
    bool isPlaying() const { return m_playing.load(); }
    double positionTicks() const { return m_position.load(); }
    void setPosition(double ticks);
    void setMetronome(bool on) { m_metronome = on; }
    bool metronome() const { return m_metronome; }

    // Recording (vocals) onto an arrangement track
    void setRecordArmed(bool on, int lane);
    bool recordArmed() const { return m_recordArmed; }
    bool isRecording() const { return m_recording.load(); }
    float inputLevel() const { return m_inputPeak.load(); }
    QString recordingsDir() const;
    void setRecordingsDir(const QString& d) { m_recordingsDir = d; } // empty = default folder

    // Live playing (keyboard, clicks in the piano roll)
    void liveNote(int channelId, int key, float velocity, bool on);
    void allLiveNotesOff();
    void previewSample(const QString& path);
    void stopPreview();

    // Call (main thread) after any project change:
    // loads samples, prepares audio clips, creates/destroys plugins.
    void syncRuntime();
    static void pushParams(PluginInstance& plugin, std::vector<float>& sent, const std::vector<float>& values,
                           const std::vector<ParamInfo>& infos);
    static constexpr int kMeterParamId = 9000; // kit::kMeterParamId
    // Plugins (main thread)
    PluginInstance* channelPlugin(int channelId);
    PluginInstance* effectPlugin(int uid);
    void storePluginStates(); // copies plugin states into the project (before saving)
    QString lastError() const { return m_lastError; }

    // Metering
    float trackPeak(int track, int side) const;
    float effectReduction(int uid) const;

    // Offline export. Non-empty stemsDir => one WAV per mixer track.
    struct ExportOptions {
        QString wavPath, mp3Path, stemsDir;
        int bits = 24;
        int mp3Kbps = 320;
        double tailSeconds = 2.0;
    };
    bool exportSong(const ExportOptions& opt, std::function<bool(double)> progress, QString* error);

    // Called from the audio callbacks
    void audioCallback(float* out, int frames);
    void captureCallback(const float* in, int frames);

signals:
    void recordingFinished(int clipId);
    void transportChanged();

private:
    struct ChannelRT {
        InstrumentType type = InstrumentType::Sampler;
        std::unique_ptr<Instrument> inst;
        std::unique_ptr<PluginInstance> plugin;
        QString pluginPath;
        QString samplePath;
        bool native = false;       // native VST3 plugin driven by the project's parameters
        std::vector<float> sent;   // parameter values already sent to the plugin
        std::vector<NoteEvent> events;
        std::vector<float> bufL, bufR;
    };
    struct EffectRT {
        EffectType type = EffectType::EQ;
        std::unique_ptr<PluginInstance> plugin;
        QString pluginPath;
        bool native = false;
        std::vector<float> sent;
        std::atomic<float> reduction { 0.f };
    };
    struct LiveEvent { int channel; int key; float vel; bool on; };
    struct ScheduledOff { int channel; int key; int tag; double tick; };

    void renderBlock(float* outL, float* outR, int n, bool realtime);
    void renderSub(int n, bool realtime);
    void collectEvents(double t0, double t1, int n, double ticksPerSample);
    void addPatternEvents(const Pattern& pat, int clipStart, int clipEnd, int clipOffset, int clipId,
                          double t0, double t1, int n, double ticksPerSample);
    void applyAutomation(double tick);
    void renderAudioClips(double t0, int n, double ticksPerSample);
    void processMixer(int n);
    void resetAllState();
    double loopLength() const;

    Project& m_project;
    ma_device* m_device = nullptr;         // output (always open)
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
    std::atomic<bool> m_offline { false };
    bool m_metronome = false;
    double m_metroPhase = 0, m_metroEnv = 0, m_metroFreq = 1000;

    std::map<int, std::unique_ptr<ChannelRT>> m_channels;
    std::map<int, std::unique_ptr<EffectRT>> m_effects;
    std::map<int, SamplePtr> m_audioClips; // clip id -> ready (stretched) buffer
    unsigned m_syncedVersion = 0;

    std::mutex m_liveMutex;
    std::vector<LiveEvent> m_live;
    std::vector<ScheduledOff> m_pendingOffs; // sounding notes (for a clean stop)
    SamplePtr m_preview;
    double m_previewPos = 0;

    // Mixer buses
    std::vector<std::array<std::vector<float>, 2>> m_tracks;      // input/output of each track
    std::vector<std::array<std::vector<float>, 2>> m_trackOut;    // post-effects output (sidechain, stems)
    std::array<std::array<std::atomic<float>, 2>, MAX_TRACKS> m_peaks {};
    std::vector<float> m_tmpL, m_tmpR;
    float* m_outL = nullptr;
    float* m_outR = nullptr;
    int m_outPos = 0;

    // Recording
    bool m_recordArmed = false;
    int m_recordLane = 2;
    std::atomic<bool> m_recording { false };
    double m_recordStartTick = 0;
    std::mutex m_recMutex;
    std::vector<float> m_recL, m_recR;
    std::atomic<float> m_inputPeak { 0.f };
    void finishRecording();

    // Per-track capture during stem export
    std::vector<std::vector<float>>* m_stemCapture = nullptr;
};

} // namespace halfstar
