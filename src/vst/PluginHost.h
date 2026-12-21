#pragma once
// Plugin hosting interface (VST3). The engine only knows this interface, so
// the build still works without the VST3 SDK.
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
    double ppqPosition = 0.0;  // position in beats (quarter notes)
    bool playing = false;
};

class PluginInstance {
public:
    virtual ~PluginInstance() = default;
    virtual QString name() const = 0;
    virtual bool isInstrument() const = 0;
    // Instruments overwrite L/R. Effects process in place.
    // sideL/sideR: optional sidechain input (fed to the plugin's auxiliary input bus)
    virtual void process(float* L, float* R, int n, const std::vector<NoteEvent>& events, const TransportInfo& t,
                         const float* sideL = nullptr, const float* sideR = nullptr) = 0;
    // Queues a parameter change (normalized 0..1) for the next process() call
    virtual void setParameter(int id, double normalized) { (void)id; (void)normalized; }
    // Last value (normalized) the plugin reported for a read-only output parameter (meters)
    virtual double outputValue(int id) const { (void)id; return 0.0; }
    // Samples between the input of the plugin and its output (look-ahead, spectral effects...)
    virtual int latency() const { return 0; }
    virtual void allNotesOff() {}
    virtual void reset() {} // clears tails and internal state (deactivate + activate)
    virtual QByteArray saveState() = 0;
    virtual void loadState(const QByteArray& state) = 0;
    virtual bool hasEditor() const = 0;
    virtual void showEditor() = 0;
};

class PluginHost {
public:
    static bool available();                       // built with the VST3 SDK?
    static QStringList searchPaths();
    static QList<PluginDescription> scan();         // installed VST3 plugins
    static std::unique_ptr<PluginInstance> load(const QString& path, bool wantInstrument,
                                                float sampleRate, int maxBlock, QString* error);
};

} // namespace halfstar
