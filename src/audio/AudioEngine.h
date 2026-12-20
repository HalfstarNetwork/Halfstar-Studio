#pragma once
// Moteur audio : séquenceur, instruments, table de mixage, enregistrement, export.
#include "Instruments.h"
#include "core/Project.h"
#include "dsp/Effects.h"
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

// Pattern joué en mode « Pattern » (mis à jour par l'interface)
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
    void shutdown();
    bool isRunning() const { return m_device != nullptr; }
    float sampleRate() const { return m_sr; }
    QString deviceName() const { return m_deviceName; }
    bool hasInput() const { return m_hasInput; }

    // Transport
    void play();
    void stop();
    void togglePlay() { isPlaying() ? stop() : play(); }
    bool isPlaying() const { return m_playing.load(); }
    double positionTicks() const { return m_position.load(); }
    void setPosition(double ticks);
    void setMetronome(bool on) { m_metronome = on; }
    bool metronome() const { return m_metronome; }

    // Enregistrement (voix) sur une piste de l'arrangement
    void setRecordArmed(bool on, int lane);
    bool recordArmed() const { return m_recordArmed; }
    bool isRecording() const { return m_recording.load(); }
    float inputLevel() const { return m_inputPeak.load(); }
    QString recordingsDir() const;

    // Jeu en direct (clavier, clics dans le piano roll)
    void liveNote(int channelId, int key, float velocity, bool on);
    void allLiveNotesOff();
    void previewSample(const QString& path);
    void stopPreview();

    // À appeler (thread principal) après toute modification du projet :
    // charge les samples, prépare les clips audio, crée/détruit les plugins.
    void syncRuntime();
    // Plugins (thread principal)
    PluginInstance* channelPlugin(int channelId);
    PluginInstance* effectPlugin(int uid);
    void storePluginStates(); // copie l'état des plugins dans le projet (avant sauvegarde)
    QString lastError() const { return m_lastError; }

    // Indicateurs
    float trackPeak(int track, int side) const;
    float effectReduction(int uid) const;

    // Export hors-temps réel. stemsDir non vide => une piste WAV par piste de mixage.
    struct ExportOptions {
        QString wavPath, mp3Path, stemsDir;
        int bits = 24;
        int mp3Kbps = 320;
        double tailSeconds = 2.0;
    };
    bool exportSong(const ExportOptions& opt, std::function<bool(double)> progress, QString* error);

    // Appelé par le callback audio
    void audioCallback(float* out, const float* in, int frames);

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
        std::vector<NoteEvent> events;
        std::vector<float> bufL, bufR;
    };
    struct EffectRT {
        EffectType type = EffectType::EQ;
        std::unique_ptr<dsp::Effect> fx;
        std::unique_ptr<PluginInstance> plugin;
        QString pluginPath;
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
    ma_device* m_device = nullptr;
    float m_sr = 48000.f;
    QString m_deviceName;
    bool m_hasInput = false;
    QString m_lastError;

    std::atomic<bool> m_playing { false };
    std::atomic<double> m_position { 0.0 };
    std::atomic<bool> m_offline { false };
    bool m_metronome = false;
    double m_metroPhase = 0, m_metroEnv = 0, m_metroFreq = 1000;

    std::map<int, std::unique_ptr<ChannelRT>> m_channels;
    std::map<int, std::unique_ptr<EffectRT>> m_effects;
    std::map<int, SamplePtr> m_audioClips; // id de clip -> buffer prêt (étiré)
    unsigned m_syncedVersion = 0;

    std::mutex m_liveMutex;
    std::vector<LiveEvent> m_live;
    std::vector<ScheduledOff> m_pendingOffs; // notes en cours (pour stop propre)
    SamplePtr m_preview;
    double m_previewPos = 0;

    // Bus de mixage
    std::vector<std::array<std::vector<float>, 2>> m_tracks;      // entrée/sortie de chaque piste
    std::vector<std::array<std::vector<float>, 2>> m_trackOut;    // sortie post-effets (sidechain, stems)
    std::array<std::array<std::atomic<float>, 2>, MAX_TRACKS> m_peaks {};
    std::vector<float> m_tmpL, m_tmpR;
    float* m_outL = nullptr;
    float* m_outR = nullptr;
    int m_outPos = 0;

    // Enregistrement
    bool m_recordArmed = false;
    int m_recordLane = 2;
    std::atomic<bool> m_recording { false };
    double m_recordStartTick = 0;
    std::mutex m_recMutex;
    std::vector<float> m_recL, m_recR;
    std::atomic<float> m_inputPeak { 0.f };
    const float* m_in = nullptr;
    void finishRecording();

    // Capture des pistes séparées pendant l'export
    std::vector<std::vector<float>>* m_stemCapture = nullptr;
};

} // namespace halfstar
