#pragma once
// Échantillons audio en mémoire + cache partagé (chargement WAV/MP3/FLAC via miniaudio).
#include <QHash>
#include <QString>
#include <memory>
#include <mutex>
#include <vector>

namespace halfstar {

struct Sample {
    QString path;
    std::vector<float> left, right;
    float sampleRate = 48000.f;
    int frames() const { return int(left.size()); }
    double seconds() const { return sampleRate > 0 ? frames() / double(sampleRate) : 0; }
    // Mini-forme d'onde pour l'affichage (crêtes par blocs)
    std::vector<float> peaks;
    void computePeaks(int buckets = 2048);
};
using SamplePtr = std::shared_ptr<const Sample>;

class SampleCache {
public:
    static SampleCache& instance();
    void setSampleRate(float sr);
    float sampleRate() const { return m_sr; }
    // Charge (ou renvoie depuis le cache) un fichier, rééchantillonné au taux du moteur
    SamplePtr get(const QString& path, QString* error = nullptr);
    // Version étirée au tempo / transposée (signalsmith-stretch), mise en cache
    SamplePtr stretched(const QString& path, double ratio, float semitones);
    void clear();
    static SamplePtr decodeFile(const QString& path, float targetSr, QString* error = nullptr);
    static bool writeWav(const QString& path, const float* L, const float* R, int frames, int sampleRate,
                         int bits = 24, QString* error = nullptr);
    // Détection simple du tempo à partir du nom (« loop_140bpm.wav ») ou de la durée
    static double guessBpm(const QString& path, double seconds, double projectBpm);
    // Détection des transitoires (pour le découpage automatique)
    static std::vector<float> detectTransients(const Sample& s, int maxSlices = 32);

private:
    float m_sr = 48000.f;
    std::mutex m_mutex;
    QHash<QString, SamplePtr> m_cache;
    QHash<QString, SamplePtr> m_stretchCache;
};

} // namespace halfstar
