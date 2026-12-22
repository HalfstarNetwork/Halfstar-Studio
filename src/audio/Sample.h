#pragma once
// In-memory audio samples + shared cache (WAV/MP3/FLAC loading via miniaudio).
#include <QHash>
#include <QString>
#include <memory>
#include <mutex>
#include <vector>

namespace halfstar {

struct VoiceNote;

struct Sample {
    QString path;
    std::vector<float> left, right;
    float sampleRate = 48000.f;
    int frames() const { return int(left.size()); }
    double seconds() const { return sampleRate > 0 ? frames() / double(sampleRate) : 0; }
    // Small waveform for display (peak per bucket)
    std::vector<float> peaks;
    void computePeaks();
};
using SamplePtr = std::shared_ptr<const Sample>;

class SampleCache {
public:
    static SampleCache& instance();
    void setSampleRate(float sr);
    float sampleRate() const { return m_sr; }
    // Loads (or returns from cache) a file, resampled to the engine rate
    SamplePtr get(const QString& path, QString* error = nullptr);
    // Tempo-stretched / transposed version (signalsmith-stretch), cached
    // voice: the notes that were moved in it first (audio/Voice.h)
    using VoiceNotes = std::vector<VoiceNote>;
    SamplePtr stretched(const QString& path, double ratio, float semitones, const VoiceNotes* voice = nullptr);
    // The same with a tempo that changes: by[i] = { place in the result, place in the sound }, in seconds
    struct Place { double out, in; };
    SamplePtr warped(const QString& path, const std::vector<Place>& by, float semitones, const VoiceNotes* voice = nullptr);
    // Forgets the sounds that nobody uses any more once they take more than this many bytes
    void trim(size_t bytes = 512u << 20);
    void clear();
    // A file was written again: what is in memory is not what it holds any more
    void forget(const QString& path);
    // A file was copied: what is known of the first is known of the second
    void copied(const QString& from, const QString& to);
    static SamplePtr decodeFile(const QString& path, float targetSr, QString* error = nullptr);
    static bool writeWav(const QString& path, const float* L, const float* R, int frames, int sampleRate,
                         int bits = 24, QString* error = nullptr);
    // Tempo written in the file name ("loop_140bpm.wav"), 0 when there is none
    static double bpmInName(const QString& path);
    // Tempo from the file name, otherwise from the duration (see also analysis::loopTempo)
    static double guessBpm(const QString& path, double seconds, double projectBpm);
    // Transient detection (for automatic slicing)
    static std::vector<float> detectTransients(const Sample& s, int maxSlices = 32);

private:
    // The file with its notes moved; key becomes that of this version
    SamplePtr source(const QString& path, const VoiceNotes* voice, QString& key);
    float m_sr = 48000.f;
    std::mutex m_mutex;
    QHash<QString, SamplePtr> m_cache;
    QHash<QString, SamplePtr> m_stretchCache;
};

} // namespace halfstar
