#include "PluginHost.h"
#include "EditorWindow.h"
#include "Vst2Host.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <mutex>
#include <utility>

#ifdef HALFSTAR_HAS_VST3
#include <QCloseEvent>
#include <QGuiApplication>
#include <QMessageBox>
#include <QScreen>
#include <QTimer>
#include <QWidget>

#ifdef _WIN32
#include <windows.h>
#endif

#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/gui/iplugviewcontentscalesupport.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstmidicontrollers.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"
#include "halfstar/kit/SoundReceiver.h"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/eventlist.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/module.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "public.sdk/source/vst/hosting/plugprovider.h"
#include "public.sdk/source/vst/hosting/processdata.h"
#include "public.sdk/source/vst/utility/stringconvert.h"

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace halfstar::kit { DEF_CLASS_IID(ISoundReceiver) }
#endif

namespace halfstar {

static QStringList vst3Paths() {
    QStringList paths;
#ifdef _WIN32
    paths << "C:/Program Files/Common Files/VST3";
    QString local = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    if (!local.isEmpty()) paths << local + "/Programs/Common/VST3";
#elif defined(__APPLE__)
    paths << "/Library/Audio/Plug-Ins/VST3" << QDir::homePath() + "/Library/Audio/Plug-Ins/VST3";
#else
    paths << "/usr/lib/vst3" << "/usr/local/lib/vst3" << QDir::homePath() + "/.vst3";
#endif
    // folders the user added (Browser › Plugins › Add a folder)
    for (const QString& f : QSettings().value("vst3/folders").toStringList())
        if (!f.isEmpty() && !paths.contains(f)) paths << f;
    return paths;
}

QStringList PluginHost::searchPaths() {
    QStringList paths = vst3Paths();
    for (const QString& p : vst2::searchPaths()) if (!paths.contains(p)) paths << p;
    return paths;
}

#ifndef HALFSTAR_HAS_VST3

static constexpr bool kHasVst3 = false;
static QList<PluginDescription> scanVst3() { return {}; }
static std::unique_ptr<PluginInstance> loadVst3(const QString&, float, int, QString* error) {
    if (error) *error = QStringLiteral("This build has no VST3 plugin support.");
    return nullptr;
}

#else

// ---------------------------------------------------------------------------
// Single host context shared by all plugins
// ---------------------------------------------------------------------------
static HostApplication& hostContext() {
    static HostApplication* host = [] {
        auto* h = new HostApplication();
        PluginContextFactory::instance().setPluginContext(h);
        return h;
    }();
    return *host;
}

// Where a plugin draws its editor. The editor lives as long as it is open: many plugins draw nothing
// any more when the window they are in is hidden, then shown again
class PluginEditorWindow : public EditorWindow, public IPlugFrame {
public:
    PluginEditorWindow(IPtr<IEditController> controller, const QString& title) : EditorWindow(title), m_controller(controller) {}
    ~PluginEditorWindow() override { closeEditor(); }

    // IPlugFrame
    tresult PLUGIN_API resizeView(IPlugView* view, ViewRect* newSize) override {
        if (!newSize) return kInvalidArgument;
        fit(*newSize);
        view->onSize(newSize);
        return kResultOk;
    }
    tresult PLUGIN_API queryInterface(const TUID _iid, void** obj) override {
        if (FUnknownPrivate::iidEqual(_iid, IPlugFrame::iid) || FUnknownPrivate::iidEqual(_iid, FUnknown::iid)) {
            *obj = static_cast<IPlugFrame*>(this);
            return kResultOk;
        }
        *obj = nullptr;
        return kNoInterface;
    }
    uint32 PLUGIN_API addRef() override { return 1; }
    uint32 PLUGIN_API release() override { return 1; }

protected:
    bool attach() override {
        if (!m_view) return false;
#ifdef _WIN32
        m_attached = m_view->attached(reinterpret_cast<void*>(winId()), kPlatformTypeHWND) == kResultOk;
#else
        m_attached = m_view->attached(reinterpret_cast<void*>(winId()), kPlatformTypeX11EmbedWindowID) == kResultOk;
#endif
        if (!m_attached) { detach(); return false; }
#ifdef _WIN32
        // The first picture of the window may come after the one of the plugin
        QTimer::singleShot(100, this, [this] { if (m_attached) RedrawWindow(reinterpret_cast<HWND>(winId()), nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN); });
#endif
        return true;
    }
    void detach() override {
        if (!m_view) return;
        if (std::exchange(m_attached, false)) m_view->removed();
        m_view->setFrame(nullptr);
        m_view = nullptr;
        m_usual = {};
    }
    void fitToPlugin() override {
        if (!m_view) {
            m_view = owned(m_controller->createView(ViewType::kEditor));
            if (!m_view) return;
            m_view->setFrame(this);
        }
        ViewRect r;
        if (m_view->getSize(&r) != kResultOk) return;
        if (m_usual.isEmpty()) m_usual = QSize(std::max(1, int(r.getWidth())), std::max(1, int(r.getHeight())));
        fit(r);
    }
    void grow(QSize room) override {
        if (!m_attached || m_usual.isEmpty()) return;
        const double w = std::floor(room.width() * scale()), h = std::floor(room.height() * scale());
        const double wanted = std::min(w / m_usual.width(), h / m_usual.height());      // times its usual size
        const auto now = [&] { ViewRect r; return m_view->getSize(&r) == kResultOk ? QSize(int(r.getWidth()), int(r.getHeight())) : QSize(); };
        const auto fits = [&](QSize s) { return s.width() <= w + 1 && s.height() <= h + 1; };
        const auto close = [&] { const QSize s = now(); return fits(s) && std::max(s.width() / w, s.height() / h) > 0.93; };
        // Those whose window can be drawn larger: they say which sizes they accept
        if (m_view->canResize() == kResultTrue) {
            for (double k = wanted; k > 0.2; k *= 0.95) {
                ViewRect r(0, 0, int32(m_usual.width() * k), int32(m_usual.height() * k));
                m_view->checkSizeConstraint(&r);
                if (!fits(QSize(int(r.getWidth()), int(r.getHeight())))) continue;
                fit(r);
                m_view->onSize(&r);
                break;
            }
            if (close()) return;
        }
        // The others may know how to draw everything larger, as for a screen with tiny pixels
        FUnknownPtr<IPlugViewContentScaleSupport> zoom(m_view);
        if (!zoom) return;
        const QSize before = now();
        for (double k = std::clamp(std::floor(wanted * 20) / 20, 0.5, 4.0); k >= 0.5; k -= k > 1.5 ? 0.25 : 0.1) {
            if (zoom->setContentScaleFactor(float(k)) != kResultTrue) break;
            if (const QSize s = now(); fits(s) || s == before) break;       // some only have a few sizes, or ignore it
        }
        ViewRect r;
        if (m_view->getSize(&r) == kResultOk) fit(r);
    }
    void resizeEvent(QResizeEvent* e) override {
        QWidget::resizeEvent(e);
        if (!m_attached) return;
        ViewRect r(0, 0, int32(std::lround(width() * scale())), int32(std::lround(height() * scale())));
        m_view->onSize(&r);
    }

private:
    // Plugins count in pixels of the screen, Qt in its own units: they differ when Windows scales the display
    qreal scale() const {
#ifdef __APPLE__
        return 1.0;
#else
        return devicePixelRatioF();
#endif
    }
    void fit(const ViewRect& r) {
        const QSize size(int(std::ceil(std::max(200, int(r.getWidth())) / scale())), int(std::ceil(std::max(100, int(r.getHeight())) / scale())));
        if (m_view->canResize() == kResultTrue) { setMinimumSize(0, 0); setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX); resize(size); }
        else setFixedSize(size);
    }
    IPtr<IEditController> m_controller;
    IPtr<IPlugView> m_view;
    bool m_attached = false;
    QSize m_usual;      // when it opened, in pixels of the screen: its proportions
};

class Vst3Instance : public PluginInstance, public IComponentHandler {
public:
    VST3::Hosting::Module::Ptr module;
    std::unique_ptr<PlugProvider> provider;
    IPtr<IComponent> component;
    IPtr<IEditController> controller;
    IPtr<IAudioProcessor> processor;
    HostProcessData data;
    EventList events { 1024 };     // the default (50) loses notes
    struct Sounding { int key, tag, channel; };
    std::vector<Sounding> sounding;         // the notes that were begun and not ended
    EventList played { 1024 };
    ParameterChanges inChanges, outChanges;
    ProcessContext context {};
    QString m_name;
    bool m_instrument = false;
    float m_sr = 48000;
    std::vector<float> inL, inR;
    std::vector<std::pair<int, double>> pendingParams;
    std::vector<std::pair<int, double>> outputValues;
    bool hasSideBus = false;
    bool halfstar = false;      // made with the Plugin Kit
    std::unique_ptr<PluginEditorWindow> editor;

    // Three parts of a plugin never talk to each other directly: its window, its sound (audio
    // thread) and what describes its settings (main thread). What one says waits here for the others
    std::mutex exchange;
    std::vector<std::pair<int, double>> forController;
    Feedback feedback;

    ~Vst3Instance() override {
        editor.reset();
        if (controller) controller->setComponentHandler(nullptr);
        if (processor) processor->setProcessing(false);
        if (component) component->setActive(false);
        data.unprepare();
        processor = nullptr;
        controller = nullptr;
        component = nullptr;
        provider.reset();
    }

    QString name() const override { return m_name; }
    bool isInstrument() const override { return m_instrument; }

    static void put(std::vector<std::pair<int, double>>& list, int id, double value) {
        for (auto& p : list) if (p.first == id) { p.second = value; return; }
        list.push_back({ id, value });
    }
    void setParameter(int id, double normalized) override {
        const std::lock_guard g(exchange);
        put(pendingParams, id, normalized);
        put(forController, id, normalized);
    }

    // --- IComponentHandler: a knob is turned in the window of the plugin ---
    tresult PLUGIN_API beginEdit(ParamID) override { return kResultOk; }
    tresult PLUGIN_API performEdit(ParamID id, ParamValue value) override {
        const std::lock_guard g(exchange);
        put(pendingParams, int(id), value);     // without this, the knob turns and nothing is heard
        for (auto& e : feedback.edits) if (e.id == id) { e.value = value; return kResultOk; }
        feedback.edits.push_back({ id, value, false });
        return kResultOk;
    }
    tresult PLUGIN_API endEdit(ParamID id) override {
        const std::lock_guard g(exchange);
        for (auto& e : feedback.edits) if (e.id == id) { e.done = true; return kResultOk; }
        // Released after its last move was taken
        feedback.edits.push_back({ id, controller ? controller->getParamNormalized(id) : 0.0, true });
        return kResultOk;
    }
    tresult PLUGIN_API restartComponent(int32 flags) override {
        const std::lock_guard g(exchange);
        if (flags & kParamValuesChanged) feedback.valuesChanged = true;
        if (flags & kLatencyChanged) feedback.latencyChanged = true;
        return kResultOk;
    }
    tresult PLUGIN_API queryInterface(const TUID _iid, void** obj) override {
        if (FUnknownPrivate::iidEqual(_iid, IComponentHandler::iid) || FUnknownPrivate::iidEqual(_iid, FUnknown::iid)) {
            *obj = static_cast<IComponentHandler*>(this);
            return kResultOk;
        }
        *obj = nullptr;
        return kNoInterface;
    }
    uint32 PLUGIN_API addRef() override { return 1; }       // belongs to the engine
    uint32 PLUGIN_API release() override { return 1; }

    // --- Settings ---
    std::vector<PluginParam> parameters() override {
        std::vector<PluginParam> out;
        if (!controller) return out;
        for (int32 i = 0, n = controller->getParameterCount(); i < n; ++i) {
            ParameterInfo info {};
            if (controller->getParameterInfo(i, info) != kResultOk) continue;
            if (!(info.flags & ParameterInfo::kCanAutomate) || (info.flags & (ParameterInfo::kIsReadOnly | ParameterInfo::kIsHidden))) continue;
            PluginParam p;
            p.id = info.id;
            p.name = QString::fromStdString(VST3::StringConvert::convert(info.title)).trimmed();
            // Some plugins list the controllers of a keyboard, by the thousand
            if (p.name.isEmpty() || p.name.startsWith(QLatin1String("MIDI CC "))) continue;
            p.unit = QString::fromStdString(VST3::StringConvert::convert(info.units)).trimmed();
            p.steps = std::max<int32>(0, info.stepCount);
            p.def = p.info().toValue(float(info.defaultNormalizedValue));
            p.value = parameterValue(p);
            out.push_back(p);
        }
        return out;
    }
    float parameterValue(const PluginParam& p) override {
        return controller ? p.info().toValue(float(controller->getParamNormalized(p.id))) : p.value;
    }
    QString parameterText(unsigned id, double normalized) override {
        String128 text {};
        if (!controller || controller->getParamStringByValue(id, std::clamp(normalized, 0.0, 1.0), text) != kResultOk) return {};
        return QString::fromStdString(VST3::StringConvert::convert(text)).trimmed();
    }
    // The programs are the steps of a setting made for this
    const ParameterInfo* programInfo() {
        if (!controller) return nullptr;
        for (int32 i = 0, n = controller->getParameterCount(); i < n; ++i)
            if (controller->getParameterInfo(i, m_programInfo) == kResultOk && (m_programInfo.flags & ParameterInfo::kIsProgramChange) && m_programInfo.stepCount > 0) return &m_programInfo;
        return nullptr;
    }
    QStringList programs() override {
        QStringList out;
        if (const auto* p = programInfo())
            for (int i = 0; i <= std::min<int>(p->stepCount, 1023); ++i) {
                const QString name = parameterText(p->id, double(i) / p->stepCount);
                out << (name.isEmpty() ? QStringLiteral("Program %1").arg(i + 1) : name);
            }
        return out;
    }
    int program() override {
        const auto* p = programInfo();
        return p ? std::min<int>(p->stepCount, int(controller->getParamNormalized(p->id) * (p->stepCount + 1))) : -1;
    }
    void setProgram(int index) override {
        const auto* p = programInfo();
        if (!p || index < 0 || index > p->stepCount) return;
        const double value = double(index) / p->stepCount;
        controller->setParamNormalized(p->id, value);
        const std::lock_guard g(exchange);
        put(pendingParams, int(p->id), value);
        feedback.valuesChanged = true;
    }
    ParameterInfo m_programInfo {};
    Feedback takeFeedback() override {
        std::vector<std::pair<int, double>> set;
        Feedback out;
        {
            const std::lock_guard g(exchange);
            if (!forController.empty()) {
                set.swap(forController);
                forController.reserve(256);     // filled on the audio thread
            }
            std::swap(out, feedback);
        }
        if (controller) for (const auto& [id, value] : set) controller->setParamNormalized(ParamID(id), value);
        return out;
    }
    void editLikeWindow(unsigned id, double normalized) override {
        if (controller) controller->setParamNormalized(id, normalized);
        beginEdit(id);
        performEdit(id, normalized);
        endEdit(id);
    }
    int wheelParam = -1, modulationParam = -1, pressureParam = -1;
    int controllerParameter(int c) const override { return c == kPitchBend ? wheelParam : c == kCtrlModWheel ? modulationParam : c == kAfterTouch ? pressureParam : -1; }
    double outputValue(int id) const override {
        for (auto& o : outputValues) if (o.first == id) return o.second;
        return 0.0;
    }
    void process(float* L, float* R, int n, const std::vector<NoteEvent>& evs, const TransportInfo& t,
                 const float* sideL, const float* sideR) override {
        if (!processor) return;
        inChanges.clearQueue();
        {
            const std::lock_guard g(exchange);
            for (const auto& [id, value] : pendingParams) {
                int32 index = 0;
                if (auto* q = inChanges.addParameterData(ParamID(id), index)) {
                    int32 point = 0;
                    q->addPoint(0, value, point);
                }
            }
            pendingParams.clear();
        }
        events.clear();
        for (auto& e : evs) {
            const auto same = std::find_if(sounding.begin(), sounding.end(), [&](const Sounding& s) { return s.key == e.key && s.tag == e.voiceTag; });
            // The end goes to the channel where the note began: plugins from elsewhere look there
            const int channel = same != sounding.end() ? same->channel : 0;
            if (same != sounding.end()) {
                if (e.on) {             // begun twice, it would only be ended once
                    Event end {};
                    end.sampleOffset = e.offset;
                    end.type = Event::kNoteOffEvent;
                    end.noteOff.channel = int16(channel); end.noteOff.pitch = int16(e.key);
                    end.noteOff.noteId = e.voiceTag ? e.voiceTag : -1;
                    events.addEvent(end);
                }
                sounding.erase(same);
            }
            if (e.on) sounding.push_back({ e.key, e.voiceTag, e.slide ? 1 : 0 });
            Event ev {};
            ev.busIndex = 0;
            ev.sampleOffset = e.offset;
            if (e.on) {
                ev.type = Event::kNoteOnEvent;
                // Slides go to MIDI channel 2 (Halfstar convention, understood by the native 808)
                ev.noteOn.channel = e.slide ? 1 : 0; ev.noteOn.pitch = int16(e.key); ev.noteOn.velocity = e.velocity;
                ev.noteOn.noteId = e.voiceTag ? e.voiceTag : -1; ev.noteOn.length = 0; ev.noteOn.tuning = e.tune * 100.f;
            } else {
                ev.type = Event::kNoteOffEvent;
                ev.noteOff.channel = int16(channel); ev.noteOff.pitch = int16(e.key); ev.noteOff.velocity = 0;
                ev.noteOff.noteId = e.voiceTag ? e.voiceTag : -1; ev.noteOff.tuning = 0;
            }
            events.addEvent(ev);
            if (e.on && e.pan != 0.f && e.voiceTag) {       // VST3 gives a note its pan just after it began
                Event place {};
                place.sampleOffset = e.offset;
                place.type = Event::kNoteExpressionValueEvent;
                place.noteExpressionValue.typeId = kPanTypeID;
                place.noteExpressionValue.noteId = e.voiceTag;
                place.noteExpressionValue.value = (double(e.pan) + 1) / 2;
                events.addEvent(place);
            }
        }
        context.state = ProcessContext::kTempoValid | ProcessContext::kProjectTimeMusicValid | ProcessContext::kBarPositionValid | ProcessContext::kTimeSigValid |
                        (t.playing ? ProcessContext::kPlaying : 0);
        context.sampleRate = m_sr;
        context.tempo = t.bpm;
        context.projectTimeMusic = t.ppqPosition;
        context.projectTimeSamples = TSamples(std::llround(t.ppqPosition * 60.0 / std::max(1.0, t.bpm) * m_sr));
        const double bar = 4.0 * t.beats / t.unit;
        context.barPositionMusic = std::floor(t.ppqPosition / bar) * bar;
        context.timeSigNumerator = t.beats;
        context.timeSigDenominator = t.unit;

        int done = 0;
        while (done < n) {
            int m = std::min(n - done, int(inL.size()));
            data.numSamples = m;
            // Other plugins were told at their setup that they play live, and may not expect a change
            data.processMode = halfstar && t.offline ? kOffline : kRealtime;
            data.processContext = &context;
            data.inputEvents = &events;
            data.inputParameterChanges = &inChanges;
            data.outputParameterChanges = &outChanges;
            played.clear();
            data.outputEvents = &played;
            if (data.numInputs > 0 && data.inputs[0].numChannels >= 2) {
                std::copy(L + done, L + done + m, data.inputs[0].channelBuffers32[0]);
                std::copy(R + done, R + done + m, data.inputs[0].channelBuffers32[1]);
            } else if (data.numInputs > 0 && data.inputs[0].numChannels == 1) {
                // A plugin in mono hears the middle
                for (int i = 0; i < m; ++i) data.inputs[0].channelBuffers32[0][i] = 0.5f * (L[done + i] + R[done + i]);
            }
            if (hasSideBus && data.numInputs > 1 && data.inputs[1].numChannels >= 2) {
                // Without an external source the plugin hears its own input
                const float* sl = sideL ? sideL : L;
                const float* sr = sideL ? (sideR ? sideR : sideL) : R;
                std::copy(sl + done, sl + done + m, data.inputs[1].channelBuffers32[0]);
                std::copy(sr + done, sr + done + m, data.inputs[1].channelBuffers32[1]);
            }
            outChanges.clearQueue();
            if (processor->process(data) == kResultOk && data.numOutputs > 0 && data.outputs[0].numChannels > 0) {
                auto& out = data.outputs[0];
                float* oL = out.channelBuffers32[0];
                float* oR = out.numChannels > 1 ? out.channelBuffers32[1] : oL;
                std::copy(oL, oL + m, L + done);
                std::copy(oR, oR + m, R + done);
                for (const Listener& to : m_listeners) {
                    if (to.pair < 1 || to.pair >= data.numOutputs || data.outputs[to.pair].numChannels < 1 || !std::binary_search(usedOutputs.begin(), usedOutputs.end(), to.pair)) continue;
                    const auto& other = data.outputs[to.pair];
                    const float* l = other.channelBuffers32[0];
                    const float* r = other.numChannels > 1 ? other.channelBuffers32[1] : l;
                    for (int i = 0; i < m; ++i) { to.left[done + i] += l[i]; to.right[done + i] += r[i]; }
                }
            }
            if (m_notesTo) for (int32 i = 0; i < played.getEventCount(); ++i) {
                Event e {};
                if (played.getEvent(i, e) != kResultOk) continue;
                const int at = done + std::clamp<int>(e.sampleOffset, 0, m - 1);
                if (e.type == Event::kNoteOnEvent) m_notesTo->push_back({ at, e.noteOn.velocity > 0.f, e.noteOn.pitch, e.noteOn.velocity });
                else if (e.type == Event::kNoteOffEvent) m_notesTo->push_back({ at, false, e.noteOff.pitch, 0.f });
            }
            for (int32 i = 0; i < outChanges.getParameterCount(); ++i) {
                IParamValueQueue* q = outChanges.getParameterData(i);
                const int32 pts = q ? q->getPointCount() : 0;
                if (pts <= 0) continue;
                int32 off = 0;
                ParamValue v = 0;
                q->getPoint(pts - 1, off, v);
                const int id = int(q->getParameterId());
                bool found = false;
                for (auto& o : outputValues) if (o.first == id) { o.second = v; found = true; }
                if (!found) outputValues.push_back({ id, v });
            }
            inChanges.clearQueue();
            events.clear();
            done += m;
        }
    }

    QStringList outputs() override {
        QStringList out;
        if (!component || !m_instrument) return out;
        for (int32 i = 1, n = component->getBusCount(kAudio, kOutput); i < n; ++i) {
            BusInfo info {};
            const QString name = component->getBusInfo(kAudio, kOutput, i, info) == kResultOk ? QString::fromStdString(VST3::StringConvert::convert(info.name)).trimmed() : QString();
            out << (name.isEmpty() ? QStringLiteral("Output %1").arg(i + 1) : name);
        }
        return out;
    }
    // A plugin only fills the outputs it was told about, and only hears of them while it is stopped
    void useOutputs(const std::vector<int>& pairs) override {
        if (!component || !processor || pairs == usedOutputs) return;
        allNotesOff();
        processor->setProcessing(false);
        component->setActive(false);
        for (const int p : usedOutputs) if (!std::binary_search(pairs.begin(), pairs.end(), p)) component->activateBus(kAudio, kOutput, p, false);
        for (const int p : pairs) if (p < component->getBusCount(kAudio, kOutput)) component->activateBus(kAudio, kOutput, p, true);
        usedOutputs = pairs;
        component->setActive(true);
        processor->setProcessing(true);
    }
    std::vector<int> usedOutputs;

    int latency() const override { return processor ? int(std::min<uint32>(processor->getLatencySamples(), 1u << 20)) : 0; }

    void allNotesOff() override {
        if (!processor || !m_instrument) return;
        std::vector<NoteEvent> offs;
        // exactly the notes that sound: plugins match them by their tag
        for (const Sounding& s : sounding) offs.push_back({ 0, false, s.key, 0.f, false, s.tag });
        if (offs.empty()) return;
        std::vector<float> l(64), r(64);
        TransportInfo t;
        process(l.data(), r.data(), 64, offs, t, nullptr, nullptr);
        sounding.clear();
    }

    void reset() override {
        if (!processor || !component) return;
        allNotesOff();          // it forgets its notes: each has its end before
        processor->setProcessing(false);
        component->setActive(false);
        component->setActive(true);
        processor->setProcessing(true);
    }
    void setSound(const float* left, const float* right, int samples, float sampleRate) override {
        if (FUnknownPtr<kit::ISoundReceiver> receiver(component); receiver) receiver->setSound(left, right, samples, sampleRate);
    }
    QByteArray saveState() override {
        QByteArray out;
        if (!component) return out;
        IPtr<MemoryStream> cs = owned(new MemoryStream());
        IPtr<MemoryStream> ctl = owned(new MemoryStream());
        component->getState(cs);
        if (controller) controller->getState(ctl);
        QDataStream ds(&out, QIODevice::WriteOnly);
        ds << QByteArray(cs->getData(), int(cs->getSize())) << QByteArray(ctl->getData(), int(ctl->getSize()));
        return out;
    }

    void loadState(const QByteArray& state) override {
        if (!component || state.isEmpty()) return;
        QByteArray cs, ctl;
        QDataStream ds(state);
        ds >> cs >> ctl;
        if (!cs.isEmpty()) {
            IPtr<MemoryStream> s = owned(new MemoryStream(cs.data(), cs.size()));
            component->setState(s);
            if (controller) {
                IPtr<MemoryStream> s2 = owned(new MemoryStream(cs.data(), cs.size()));
                controller->setComponentState(s2);
            }
        }
        if (controller && !ctl.isEmpty()) {
            IPtr<MemoryStream> s = owned(new MemoryStream(ctl.data(), ctl.size()));
            controller->setState(s);
        }
    }

    bool hasEditor() const override { return controller != nullptr; }

    EditorWindow* editorWindow() override {
        if (!editor && controller) editor = std::make_unique<PluginEditorWindow>(controller, m_name);
        return editor.get();
    }
    void showEditor() override {
        if (!controller) return;
        if (!editorWindow()->open()) QMessageBox::information(nullptr, m_name, QStringLiteral("This plugin has no window of its own, or it could not be opened."));
    }
};

static constexpr bool kHasVst3 = true;

static QList<PluginDescription> scanVst3() {
    hostContext();
    QList<PluginDescription> list;
    for (const QString& root : vst3Paths()) {
        QDirIterator it(root, { "*.vst3" }, QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString path = it.next();
            if (path.contains(".vst3/")) continue; // inside a bundle
            std::string err;
            auto mod = VST3::Hosting::Module::create(path.toStdString(), err);
            if (!mod) continue;
            for (auto& ci : mod->getFactory().classInfos()) {
                if (ci.category() != kVstAudioEffectClass) continue;
                PluginDescription d;
                d.name = QString::fromStdString(ci.name());
                d.vendor = QString::fromStdString(ci.vendor());
                d.path = path;
                d.instrument = QString::fromStdString(ci.subCategoriesString()).contains("Instrument");
                list.push_back(d);
                break;
            }
        }
    }
    return list;
}

static std::unique_ptr<PluginInstance> loadVst3(const QString& path, float sampleRate, int maxBlock, QString* error) {
    hostContext();
    std::string err;
    auto mod = VST3::Hosting::Module::create(path.toStdString(), err);
    if (!mod) {
        if (error) *error = QStringLiteral("Could not load the plugin: %1").arg(QString::fromStdString(err));
        return nullptr;
    }
    auto inst = std::make_unique<Vst3Instance>();
    inst->module = mod;
    for (auto& ci : mod->getFactory().classInfos()) {
        if (ci.category() != kVstAudioEffectClass) continue;
        inst->provider = std::make_unique<PlugProvider>(mod->getFactory(), ci, true);
        if (!inst->provider->initialize()) { inst->provider.reset(); continue; }
        inst->halfstar = ci.vendor() == "Halfstar Network";
        inst->m_name = QString::fromStdString(ci.name());
        inst->m_instrument = QString::fromStdString(ci.subCategoriesString()).contains("Instrument");
        break;
    }
    if (!inst->provider) {
        if (error) *error = QStringLiteral("This file contains no usable audio plugin.");
        return nullptr;
    }
    inst->component = inst->provider->getComponentPtr();
    inst->controller = inst->provider->getControllerPtr();
    inst->processor = FUnknownPtr<IAudioProcessor>(inst->component);
    if (!inst->processor) {
        if (error) *error = QStringLiteral("The plugin has no audio processor.");
        return nullptr;
    }

    // Main stereo buses
    SpeakerArrangement stereo = SpeakerArr::kStereo;
    int32 nIn = inst->component->getBusCount(kAudio, kInput);
    int32 nOut = inst->component->getBusCount(kAudio, kOutput);
    std::vector<SpeakerArrangement> ins(size_t(nIn), stereo), outs(size_t(nOut), stereo);
    inst->processor->setBusArrangements(ins.data(), nIn, outs.data(), nOut);
    if (nIn > 0) inst->component->activateBus(kAudio, kInput, 0, true);
    if (nIn > 1) {
        BusInfo bi {};
        if (inst->component->getBusInfo(kAudio, kInput, 1, bi) == kResultOk && bi.busType == kAux) {
            inst->component->activateBus(kAudio, kInput, 1, true);
            inst->hasSideBus = true;
        }
    }
    if (nOut > 0) inst->component->activateBus(kAudio, kOutput, 0, true);
    if (inst->component->getBusCount(kEvent, kInput) > 0) inst->component->activateBus(kEvent, kInput, 0, true);
    if (inst->component->getBusCount(kEvent, kOutput) > 0) inst->component->activateBus(kEvent, kOutput, 0, true);

    ProcessSetup setup { kRealtime, kSample32, std::min(maxBlock, 1024), double(sampleRate) };
    if (inst->processor->setupProcessing(setup) != kResultOk) {
        if (error) *error = QStringLiteral("The plugin rejected the audio setup.");
        return nullptr;
    }
    inst->m_sr = sampleRate;
    inst->pendingParams.reserve(256);
    inst->forController.reserve(256);
    if (inst->controller) inst->controller->setComponentHandler(inst.get());
    if (FUnknownPtr<IMidiMapping> midi(inst->controller); midi) {
        ParamID id = 0;
        if (midi->getMidiControllerAssignment(0, 0, kPitchBend, id) == kResultTrue) inst->wheelParam = int(id);
        if (midi->getMidiControllerAssignment(0, 0, kCtrlModWheel, id) == kResultTrue) inst->modulationParam = int(id);
        if (midi->getMidiControllerAssignment(0, 0, kAfterTouch, id) == kResultTrue) inst->pressureParam = int(id);
    }
    inst->outputValues.reserve(16);
    inst->inL.assign(size_t(setup.maxSamplesPerBlock), 0.f);
    inst->inR.assign(size_t(setup.maxSamplesPerBlock), 0.f);
    inst->data.prepare(*inst->component, setup.maxSamplesPerBlock, kSample32);
    inst->component->setActive(true);
    inst->processor->setProcessing(true);
    return inst;
}

#endif

#ifdef HALFSTAR_HAS_VST2
static constexpr bool kHasVst2 = true;
#else
static constexpr bool kHasVst2 = false;
#endif

bool PluginHost::available() { return kHasVst3 || kHasVst2; }

QList<PluginDescription> PluginHost::scan() {
    auto list = scanVst3() + vst2::scan();
    std::sort(list.begin(), list.end(), [](const PluginDescription& a, const PluginDescription& b) {
        const int by = a.name.compare(b.name, Qt::CaseInsensitive);
        return by ? by < 0 : a.format > b.format;       // VST3 first when a plugin has both
    });
    return list;
}

std::unique_ptr<PluginInstance> PluginHost::load(const QString& path, bool, float sampleRate, int maxBlock, QString* error) {
    return vst2::isPlugin(path) ? vst2::load(path, sampleRate, maxBlock, error) : loadVst3(path, sampleRate, maxBlock, error);
}

} // namespace halfstar
