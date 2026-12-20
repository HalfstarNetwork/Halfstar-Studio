#pragma once
// Interface d'hébergement de plugins (VST3). Le moteur ne connaît que cette
// interface : la build reste fonctionnelle même sans le SDK VST3.
#include "audio/Instruments.h"
#include <QByteArray>
#include <QList>
#include <QString>
#include <memory>
#include <vector>

class QWidget;

namespace halfstar {

struct PluginDescription {
    QString name;
    QString vendor;
    QString path;
    bool instrument = false;
};

struct TransportInfo {
    double bpm = 140.0;
    double ppqPosition = 0.0;  // position en temps (noires)
    bool playing = false;
};

class PluginInstance {
public:
    virtual ~PluginInstance() = default;
    virtual QString name() const = 0;
    virtual bool isInstrument() const = 0;
    // Instruments : L/R sont remplis (écrasés). Effets : traitement en place.
    virtual void process(float* L, float* R, int n, const std::vector<NoteEvent>& events, const TransportInfo& t) = 0;
    virtual void allNotesOff() {}
    virtual QByteArray saveState() = 0;
    virtual void loadState(const QByteArray& state) = 0;
    virtual bool hasEditor() const = 0;
    virtual void showEditor() = 0;
};

class PluginHost {
public:
    static bool available();                       // compilé avec le SDK VST3 ?
    static QStringList searchPaths();
    static QList<PluginDescription> scan();         // plugins VST3 installés
    static std::unique_ptr<PluginInstance> load(const QString& path, bool wantInstrument,
                                                float sampleRate, int maxBlock, QString* error);
};

} // namespace halfstar
