#pragma once
// Plugin hosting interface (VST3, and VST2 in Vst2Host.h). The engine only knows this interface, so
// the build still works without the VST3 SDK.
#include "audio/Instruments.h"
#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>
#include <memory>
#include <vector>

class QWidget;

namespace halfstar {

struct PluginDescription {
    QString name;
    QString vendor;
    QString path;
    bool instrument = false;
    QString format = QStringLiteral("VST3");      // or "VST2"
};

struct TransportInfo {
    double bpm = 140.0;
    double ppqPosition = 0.0;  // position in beats (quarter notes)
    bool playing = false;
    bool offline = false;      // an export
    int beats = 4, unit = 4;   // 4/4
};

class EditorWindow;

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
    // The parameter that a plugin gives to a controller of a keyboard (CC, or 129: the pitch
    // wheel), -1 when it has none
    virtual int controllerParameter(int controller) const { (void)controller; return -1; }
    // Last value (normalized) the plugin reported for a read-only output parameter (meters)
    virtual double outputValue(int id) const { (void)id; return 0.0; }
    // Samples between the input of the plugin and its output (look-ahead, spectral effects...)
    virtual int latency() const { return 0; }
    // --- The outputs of an instrument after the main one, in pairs: 1 is the first of them ---
    static constexpr size_t MAX_LISTENERS = 64;
    struct Listener { int pair = 0; float* left = nullptr; float* right = nullptr; };
    virtual QStringList outputs() { return {}; }                // their names, main thread
    virtual void useOutputs(const std::vector<int>& pairs) { (void)pairs; }     // in order; not while it plays
    // process() adds them to these buffers. Said before each block
    void hearOutputs(const Listener* list, size_t count) { m_listeners.assign(list, list + std::min(count, MAX_LISTENERS)); }
    // The notes that it plays itself (an arpeggiator, a pattern) are added here by process(), nullptr:
    // nobody listens
    void hearNotes(std::vector<NoteEvent>* to) { m_notesTo = to; }
    virtual void allNotesOff() {}
    // For plugins that take a sound (kit::Processor::setSound), samples 0: none
    virtual void setSound(const float* left, const float* right, int samples, float sampleRate) { (void)left; (void)right; (void)samples; (void)sampleRate; }
    virtual void reset() {} // clears tails and internal state (deactivate + activate)
    virtual QByteArray saveState() = 0;
    virtual void loadState(const QByteArray& state) = 0;
    // --- Settings of plugins from elsewhere, on the main thread ---
    virtual std::vector<PluginParam> parameters() { return {}; }        // the ones that can be automated, with their value
    virtual float parameterValue(const PluginParam& p) { return p.value; }
    // The sounds it came with, for those that leave the choice to the host. Empty when there is only one
    virtual QStringList programs() { return {}; }
    virtual int program() { return -1; }
    virtual void setProgram(int index) { (void)index; }     // its settings are then told by takeFeedback()
    virtual QString parameterText(unsigned id, double normalized) { (void)id; (void)normalized; return {}; } // "1.2 kHz"
    // What happened since the last call. Its window is also told about the values set by the host
    struct Edit { unsigned id = 0; double value = 0; bool done = false; };
    struct Feedback {
        std::vector<Edit> edits;            // knobs turned in the window of the plugin
        bool valuesChanged = false;         // another program: every value may be different
        bool latencyChanged = false;
    };
    virtual Feedback takeFeedback() { return {}; }
    // Does what its window does when a knob is turned (tests)
    virtual void editLikeWindow(unsigned id, double normalized) { (void)id; (void)normalized; }

    virtual bool hasEditor() const = 0;
    virtual void showEditor() = 0;
    virtual EditorWindow* editorWindow() { return nullptr; }    // made when it is first asked for

protected:
    PluginInstance() { m_listeners.reserve(MAX_LISTENERS); }
    std::vector<Listener> m_listeners;
    std::vector<NoteEvent>* m_notesTo = nullptr;
};

class PluginHost {
public:
    static bool available();                       // built with the VST3 SDK, or with VST2?
    static QStringList searchPaths();
    // What is in a file. Runs code of the plugin: PluginScanner does it in another process
    static QList<PluginDescription> describe(const QString& path);
    static std::unique_ptr<PluginInstance> load(const QString& path, bool wantInstrument,
                                                float sampleRate, int maxBlock, QString* error);
};

} // namespace halfstar
