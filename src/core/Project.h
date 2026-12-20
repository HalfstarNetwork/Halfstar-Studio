#pragma once
// Modèle de données d'un projet Halfstar Studio.
// Le projet est partagé entre l'interface (thread principal) et le moteur audio :
// toute modification doit se faire en tenant le verrou (Project::lock()).
#include "Params.h"
#include <QByteArray>
#include <QColor>
#include <QJsonObject>
#include <QString>
#include <map>
#include <mutex>
#include <vector>

namespace halfstar {

constexpr int PPQ = 96;                       // ticks par temps (noire)
constexpr int TICKS_PER_STEP = PPQ / 4;       // un pas = double-croche
constexpr int TICKS_PER_BAR = PPQ * 4;        // mesure 4/4
constexpr int MASTER_TRACK = 0;
constexpr int DEFAULT_INSERT_TRACKS = 16;
constexpr int MAX_EFFECTS_PER_TRACK = 8;

struct Note {
    int start = 0;          // en ticks depuis le début du pattern
    int length = TICKS_PER_STEP;
    int key = 60;           // MIDI (60 = Do central, affiché « C5 »)
    float velocity = 0.8f;
    int roll = 1;           // nombre de répétitions dans la durée (rolls de hi-hats, triolets)
    bool slide = false;     // glissando (808, synthé mono)
};

struct Channel {
    int id = 0;
    QString name;
    InstrumentType type = InstrumentType::Sampler;
    QColor color;
    int mixerTrack = 1;
    float volume = 0.8f;    // 0..1 (≈ -∞..+0 dB, courbe quadratique)
    float pan = 0.f;        // -1..1
    bool muted = false;
    std::vector<float> params;
    QString samplePath;     // sampler
    std::vector<float> slicePoints; // découpage (fractions 0..1)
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
    std::map<int, std::vector<Note>> notes; // id de canal -> notes
    int lengthTicks() const { return lengthSteps * TICKS_PER_STEP; }
};

enum class ClipType { Pattern = 0, Audio = 1, Automation = 2 };

struct AutoPoint { int tick = 0; float value = 0.5f; }; // tick relatif au clip, valeur normalisée

struct Clip {
    int id = 0;
    ClipType type = ClipType::Pattern;
    int lane = 0;
    int start = 0;          // ticks
    int length = TICKS_PER_BAR;
    int offset = 0;         // ticks ignorés au début de la source
    // Pattern
    int patternId = -1;
    // Audio
    QString audioPath;
    bool tempoSync = true;  // étirer au tempo du projet
    double sourceBpm = 0;   // tempo d'origine de la boucle
    float gain = 1.f;
    float pitch = 0.f;      // demi-tons
    // Automation
    QString paramId;
    QString paramName;
    std::vector<AutoPoint> points;
};

struct Lane {
    QString name;
    QColor color;
    int mixerTrack = 0;     // pour les clips audio (0 = master)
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

enum class ScaleType { None = 0, Minor, Major, HarmonicMinor, Phrygian, Dorian, MinorPentatonic, Count };
QString scaleName(ScaleType s);
bool noteInScale(int key, int root, ScaleType s);
QString noteName(int key);

class Project {
public:
    Project();

    std::unique_lock<std::recursive_mutex> lock() const { return std::unique_lock(m_mutex); }

    // --- données ---
    QString title = QStringLiteral("Sans titre");
    double bpm = 140.0;
    bool songMode = false;
    int scaleRoot = 9;              // La
    ScaleType scale = ScaleType::Minor;
    int loopStart = 0, loopEnd = 0; // boucle en mode morceau (0/0 = désactivée)
    std::vector<Channel> channels;
    std::vector<Pattern> patterns;
    std::vector<Lane> lanes;
    std::vector<Clip> clips;
    std::vector<MixerTrack> mixer;
    int nextId = 1;

    // Incrémenté à chaque changement de structure (canaux, effets...) pour le moteur
    unsigned structureVersion = 1;

    // --- outils ---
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
    int songLengthTicks() const;   // fin du dernier clip arrondie à la mesure
    int firstFreeMixerTrack() const;

    void clear();                  // projet vide (master + pistes)
    void setupTemplate(const QString& kitDir); // projet de départ prêt à l'emploi

    QJsonObject toJson() const;
    bool fromJson(const QJsonObject& o);
    bool save(const QString& path, QString* err = nullptr) const;
    bool load(const QString& path, QString* err = nullptr);

    static QColor paletteColor(int i);

private:
    mutable std::recursive_mutex m_mutex;
};

// --- Accès générique aux paramètres par identifiant texte (automation, boutons) ---
// Formats : "ch/<id>/vol", "ch/<id>/pan", "ch/<id>/p/<n>", "mx/<piste>/vol",
//           "mx/<piste>/pan", "fx/<piste>/<uid>/<n>"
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
