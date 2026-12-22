#include "Vst2Host.h"
#include "EditorWindow.h"

#ifndef HALFSTAR_HAS_VST2

namespace halfstar::vst2 {
QStringList searchPaths() { return {}; }
bool isPlugin(const QString&) { return false; }
QList<PluginDescription> scan() { return {}; }
QList<PluginDescription> describe(const QString&, QString*) { return {}; }
std::unique_ptr<PluginInstance> load(const QString&, float, int, QString* error) {
    if (error) *error = QStringLiteral("This build has no VST2 plugin support.");
    return nullptr;
}
} // namespace halfstar::vst2

#else

#include <QCloseEvent>
#include <QCoreApplication>
#include <QDataStream>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QMessageBox>
#include <QPointer>
#include <QSettings>
#include <QThread>
#include <QTimer>
#include <QWidget>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>
#include <map>
#include <mutex>

#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#include <elf.h>
#ifndef __cdecl
#define __cdecl
#endif
#endif

#include <vst.h>        // a free description of the interface: see THIRD_PARTY_NOTICES.md

namespace halfstar::vst2 {

namespace {

// Two structures that the header does not describe, or not as plugins expect them
struct TimeInfo {
    double samplePos = 0, sampleRate = 48000, nanoSeconds = 0, ppqPos = 0, tempo = 120, barStartPos = 0, cycleStartPos = 0, cycleEndPos = 0;
    int32_t timeSigNumerator = 4, timeSigDenominator = 4, smpteOffset = 0, smpteFrameRate = 0, samplesToNextClock = 0, flags = 0;
};
enum TimeFlag { TransportChanged = 1, Playing = 1 << 1, PpqValid = 1 << 9, TempoValid = 1 << 10, BarsValid = 1 << 11, TimeSigValid = 1 << 13 };
constexpr int kGetTime = 0x07;      // asked by the plugin
constexpr int kWantMidi = 0x06;
constexpr int kPlays = 0x08;        // told by the plugin: notes of its own
constexpr int kProgramNameOf = 0x1d;    // asked by the host: the name of any program

constexpr int kMaxEvents = 512;
struct Events {                     // the pointers follow the counter, in the same block
    int32_t count = 0;
    intptr_t reserved = 0;
    vst_event_t* list[kMaxEvents] = {};
};

// Settings that are not of the plugin: the wheels of a keyboard, and how hard its keys are held down
constexpr int kWheel = 0x7f000001, kModulation = 0x7f000002, kPressure = 0x7f000003;

intptr_t VST_FUNCTION_INTERFACE hostCallback(vst_effect_t* effect, int32_t opcode, int32_t index, int64_t value, const char* ptr, float opt);

using Entry = vst_effect_t*(VST_FUNCTION_INTERFACE*)(vst_host_callback_t);

const QString kSuffix =
#ifdef _WIN32
    QStringLiteral(".dll");
#else
    QStringLiteral(".so");
#endif

// "Shell.dll#1234": a folder can have a # in its name too
qsizetype cut(const QString& path) {
    const qsizetype at = path.lastIndexOf(QLatin1Char('#'));
    return at > 0 && path.left(at).endsWith(kSuffix, Qt::CaseInsensitive) ? at : -1;
}
QString fileOf(const QString& path) { return path.left(cut(path)); }
int32_t numberOf(const QString& path) { return cut(path) < 0 ? 0 : int32_t(path.mid(cut(path) + 1).toLongLong()); }

// While a plugin of a shell is made, it asks which one
thread_local int32_t t_wanted = 0;
// While the host turns a knob, what the plugin says about it is not news
thread_local bool t_byHost = false;
// The one that is making its sound: what it plays at another time has no place in the song
thread_local vst_effect_t* t_playing = nullptr;

// Modules stay in memory: many plugins do not survive being unloaded
Entry entryOf(const QString& file, QString* error) {
    static std::mutex mutex;
    static std::map<QString, Entry> loaded;
    const std::lock_guard g(mutex);
    if (const auto it = loaded.find(file); it != loaded.end()) return it->second;
    Entry entry = nullptr;
#ifdef _WIN32
    const std::wstring name = QDir::toNativeSeparators(QFileInfo(file).absoluteFilePath()).toStdWString();
    // No message box about a library that is missing; those next to the plugin are found
    DWORD mode = 0;
    SetThreadErrorMode(SEM_FAILCRITICALERRORS | SEM_NOOPENFILEERRORBOX, &mode);
    const HMODULE module = LoadLibraryExW(name.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    const DWORD why = GetLastError();
    SetThreadErrorMode(mode, nullptr);
    if (!module) {
        if (error) *error = why == ERROR_BAD_EXE_FORMAT ? QStringLiteral("This is a 32-bit plugin: Halfstar Studio needs its 64-bit version.")
                                                        : QStringLiteral("Could not load the plugin (Windows error %1).").arg(why);
        return nullptr;
    }
    entry = reinterpret_cast<Entry>(reinterpret_cast<void*>(GetProcAddress(module, "VSTPluginMain")));
    if (!entry) entry = reinterpret_cast<Entry>(reinterpret_cast<void*>(GetProcAddress(module, "main")));
#else
    void* module = dlopen(QFile::encodeName(file).constData(), RTLD_LAZY | RTLD_LOCAL);
    if (!module) {
        if (error) *error = QStringLiteral("Could not load the plugin: %1").arg(QString::fromLocal8Bit(dlerror()));
        return nullptr;
    }
    entry = reinterpret_cast<Entry>(dlsym(module, "VSTPluginMain"));
    if (!entry) entry = reinterpret_cast<Entry>(dlsym(module, "main"));     // its name in many Linux plugins
#endif
    if (!entry) { if (error) *error = QStringLiteral("This file is not a VST2 plugin."); return nullptr; }
    loaded[file] = entry;
    return entry;
}

vst_effect_t* create(const QString& path, QString* error) {
    const Entry entry = entryOf(fileOf(path), error);
    if (!entry) return nullptr;
    t_wanted = numberOf(path);
    vst_effect_t* e = entry(&hostCallback);
    if (!e || e->magic_number != int32_t(VST_MAGICNUMBER) || !e->control) {
        t_wanted = 0;
        if (error) *error = QStringLiteral("The plugin did not start. Its licence may be missing: open its own application first.");
        return nullptr;
    }
    return e;
}

QString ask(vst_effect_t* e, int32_t opcode, int32_t index = 0) {
    char text[512] = {};        // plugins write more than they should
    e->control(e, opcode, index, 0, text, 0.f);
    text[sizeof text - 1] = 0;
    const QString s = QString::fromUtf8(text);
    return (s.contains(QChar(QChar::ReplacementCharacter)) ? QString::fromLatin1(text) : s).trimmed();
}

bool isInstrumentEffect(vst_effect_t* e) { return (e->flags & VST_EFFECT_FLAG_INSTRUMENT) || e->control(e, VST_EFFECT_OPCODE_CATEGORY, 0, 0, nullptr, 0.f) == VST_EFFECT_CATEGORY_INSTRUMENT; }

} // namespace

class Vst2Instance;

// Where a plugin draws its editor
class Vst2Window : public EditorWindow {
public:
    Vst2Window(vst_effect_t* effect, const QString& title) : EditorWindow(title), m_effect(effect) {
        m_idle.setInterval(33);
        connect(&m_idle, &QTimer::timeout, this, [this] { if (isOpen()) m_effect->control(m_effect, VST_EFFECT_OPCODE_EDITOR_KEEP_ALIVE, 0, 0, nullptr, 0.f); });
    }
    ~Vst2Window() override { closeEditor(); }

    void fit(int w, int h) {        // in pixels of the screen
        if (w < 1 || h < 1 || w > 16000 || h > 16000) return;
        setFixedSize(int(std::ceil(std::max(120, w) / devicePixelRatioF())), int(std::ceil(std::max(60, h) / devicePixelRatioF())));
    }

protected:
    bool attach() override {
        m_effect->control(m_effect, VST_EFFECT_OPCODE_EDITOR_OPEN, 0, 0, reinterpret_cast<void*>(winId()), 0.f);
        m_idle.start();
        return true;
    }
    void detach() override {
        m_idle.stop();
        m_effect->control(m_effect, VST_EFFECT_OPCODE_EDITOR_CLOSE, 0, 0, nullptr, 0.f);
    }
    void fitToPlugin() override {
        vst_rect_t* r = nullptr;
        m_effect->control(m_effect, VST_EFFECT_OPCODE_EDITOR_GET_RECT, 0, 0, &r, 0.f);
        if (r) fit(r->right - r->left, r->bottom - r->top);
    }

private:
    vst_effect_t* m_effect;
    QTimer m_idle;
};

class Vst2Instance : public PluginInstance {
public:
    static constexpr int BLOCK = 1024;

    Vst2Instance(vst_effect_t* effect, const QString& path, float sampleRate) : m_effect(effect), m_folder(QFile::encodeName(QDir::toNativeSeparators(QFileInfo(fileOf(path)).absolutePath()))) {
        m_time.sampleRate = sampleRate;
        effect->_unknown_00 = this;         // a place kept for the host
        call(VST_EFFECT_OPCODE_INITIALIZE);
        t_wanted = 0;
        call(VST_EFFECT_OPCODE_SET_SAMPLE_RATE, 0, 0, nullptr, sampleRate);
        call(VST_EFFECT_OPCODE_SET_BLOCK_SIZE, 0, BLOCK);
        m_instrument = isInstrumentEffect(effect);
        m_name = ask(effect, VST_EFFECT_OPCODE_EFFECT_NAME);
        if (m_name.isEmpty()) m_name = ask(effect, VST_EFFECT_OPCODE_PRODUCT_NAME);
        if (m_name.isEmpty()) m_name = QFileInfo(fileOf(path)).completeBaseName();
        // Room for all the channels of the plugin, even those that are not heard
        const auto room = [](std::vector<std::vector<float>>& buffers, std::vector<float*>& pointers, int n) {
            buffers.assign(size_t(std::clamp(n, 0, 512)), std::vector<float>(BLOCK, 0.f));
            pointers.clear();
            for (auto& b : buffers) pointers.push_back(b.data());
            pointers.push_back(nullptr);
        };
        room(m_in, m_inputs, effect->num_inputs);
        room(m_out, m_outputs, effect->num_outputs);
        for (int i = 0; i < effect->num_params; ++i) m_defaults.push_back(effect->get_parameter ? effect->get_parameter(effect, uint32_t(i)) : 0.f);
        m_pending.reserve(256);
        m_applying.reserve(256);
        m_waiting.reserve(256);
        resume();
    }
    ~Vst2Instance() override {
        m_window.reset();
        const std::lock_guard g(m_busy);
        suspend();
        m_effect->_unknown_00 = nullptr;
        call(VST_EFFECT_OPCODE_DESTROY);
    }

    QString name() const override { return m_name; }
    bool isInstrument() const override { return m_instrument; }

    // ---------------------------------------------------------------------------
    // Settings
    // ---------------------------------------------------------------------------
    void setParameter(int id, double normalized) override {
        const std::lock_guard g(m_exchange);
        for (auto& p : m_pending) if (p.first == id) { p.second = normalized; return; }
        m_pending.push_back({ id, normalized });
    }
    int controllerParameter(int controller) const override { return !m_instrument ? -1 : controller == 129 ? kWheel : controller == 1 ? kModulation : controller == 128 ? kPressure : -1; }

    std::vector<PluginParam> parameters() override {
        std::vector<PluginParam> out;
        // Plugins that never thought about the question answer no for all of them
        std::vector<bool> can;
        for (int i = 0; i < m_effect->num_params; ++i) can.push_back(call(VST_EFFECT_OPCODE_PARAM_IS_AUTOMATABLE, i) != 0);
        const bool answers = std::find(can.begin(), can.end(), true) != can.end();
        for (int i = 0; i < m_effect->num_params; ++i) {
            if (answers && !can[size_t(i)]) continue;
            PluginParam p;
            p.id = unsigned(i);
            p.name = ask(m_effect, VST_EFFECT_OPCODE_PARAM_NAME, i);
            // The short name has eight letters; some also give the whole one
            vst_parameter_properties_t more {};
            if (call(VST_EFFECT_OPCODE_PARAM_PROPERTIES, i, 0, &more) == 1) {
                more.name[sizeof more.name - 1] = 0;
                if (const QString whole = QString::fromUtf8(more.name).trimmed(); whole.size() > p.name.size()) p.name = whole;
                if (more.flags & VST_PARAMETER_FLAG_SWITCH) p.steps = 1;
            }
            if (p.name.isEmpty()) continue;
            p.unit = ask(m_effect, VST_EFFECT_OPCODE_PARAM_LABEL, i);
            p.def = p.info().toValue(i < int(m_defaults.size()) ? m_defaults[size_t(i)] : 0.f);
            p.value = parameterValue(p);
            out.push_back(p);
        }
        return out;
    }
    float parameterValue(const PluginParam& p) override {
        return m_effect->get_parameter && int(p.id) < m_effect->num_params ? p.info().toValue(std::clamp(m_effect->get_parameter(m_effect, p.id), 0.f, 1.f)) : p.value;
    }
    QStringList programs() override {
        if (m_effect->num_programs < 2) return {};
        if (m_programs.isEmpty())
            for (int i = 0; i < std::min(m_effect->num_programs, 8192); ++i) {
                const QString name = ask(m_effect, kProgramNameOf, i);
                m_programs << (name.isEmpty() ? QStringLiteral("Program %1").arg(i + 1) : name);
            }
        // Some only tell the name of the one they play
        if (const int now = program(); now >= 0 && now < m_programs.size())
            if (const QString name = ask(m_effect, VST_EFFECT_OPCODE_GET_PROGRAM_NAME); !name.isEmpty()) m_programs[now] = name;
        return m_programs;
    }
    int program() override { return m_effect->num_programs < 2 ? -1 : int(call(VST_EFFECT_OPCODE_GET_PROGRAM)); }
    void setProgram(int index) override {
        if (index < 0 || index >= m_effect->num_programs) return;
        {
            const std::lock_guard g(m_busy);
            changeProgram(index);
        }
        const std::lock_guard g(m_exchange);
        m_pending.clear();          // moves meant for the sound before
        m_feedback.valuesChanged = true;
    }
    // Only the text of the value it has now can be asked
    QString parameterText(unsigned id, double normalized) override {
        if (int(id) >= m_effect->num_params || !m_effect->get_parameter || std::abs(m_effect->get_parameter(m_effect, id) - normalized) > 1e-3) return {};
        const QString text = ask(m_effect, VST_EFFECT_OPCODE_PARAM_VALUE_TO_STRING, int32_t(id)), unit = ask(m_effect, VST_EFFECT_OPCODE_PARAM_LABEL, int32_t(id));
        return text.isEmpty() || unit.isEmpty() || text.endsWith(unit) ? text : text + QLatin1Char(' ') + unit;
    }
    Feedback takeFeedback() override {
        const std::lock_guard g(m_exchange);
        Feedback out = std::exchange(m_feedback, {});
        // Few plugins say when a knob is released: it is when nothing more came since the last time
        std::vector<Edit> moving;
        for (const Edit& e : out.edits) if (!e.done && !held(e.id)) moving.push_back(e);
        for (const Edit& e : m_moving)
            if (std::none_of(out.edits.begin(), out.edits.end(), [&](const Edit& o) { return o.id == e.id; })) out.edits.push_back({ e.id, e.value, true });
        m_moving = std::move(moving);
        return out;
    }
    void editLikeWindow(unsigned id, double normalized) override {
        if (!m_effect->set_parameter) return;
        t_byHost = true;
        m_effect->set_parameter(m_effect, id, float(normalized));
        t_byHost = false;
        edited(id, normalized, false);
        edited(id, normalized, true);
    }

    // ---------------------------------------------------------------------------
    // Sound
    // ---------------------------------------------------------------------------
    void process(float* L, float* R, int n, const std::vector<NoteEvent>& events, const TransportInfo& t, const float* sideL, const float* sideR) override {
        // Its settings are being read or changed as a whole: a block of silence, or of the sound as it came
        const std::unique_lock busy(m_busy, std::try_to_lock);
        if (!busy.owns_lock()) {
            const std::lock_guard g(m_exchange);
            for (const NoteEvent& e : events) if (!e.on) m_waiting.push_back(e);        // a note that ends is never forgotten
            return;
        }
        m_midiCount = 0;
        applyParameters();
        {
            const std::lock_guard g(m_exchange);
            for (const NoteEvent& e : m_waiting) addNote(e, 0);
            m_waiting.clear();
        }
        const double perSample = t.bpm / 60.0 / m_time.sampleRate, bar = 4.0 * t.beats / t.unit;
        for (int done = 0; done < n;) {
            const int m = std::min(n - done, BLOCK);
            // Where the song is
            const double ppq = t.ppqPosition + (t.playing ? done * perSample : 0);
            m_time.flags = PpqValid | TempoValid | BarsValid | TimeSigValid | (t.playing ? Playing : 0) | (t.playing != m_wasPlaying ? TransportChanged : 0);
            m_wasPlaying = t.playing;
            m_time.tempo = t.bpm;
            m_time.ppqPos = ppq;
            m_time.samplePos = std::floor(ppq * 60.0 / std::max(1.0, t.bpm) * m_time.sampleRate + 0.5);
            m_time.barStartPos = std::floor(ppq / bar) * bar;
            m_time.timeSigNumerator = t.beats;
            m_time.timeSigDenominator = t.unit;
            for (const NoteEvent& e : events) if ((e.offset >= done || done == 0) && (e.offset < done + m || done + m >= n)) addNote(e, std::clamp(e.offset - done, 0, m - 1));
            m_done = done;
            m_length = m;
            t_playing = m_effect;
            if (m_midiCount > 0) {
                m_events.count = m_midiCount;
                for (int i = 0; i < m_midiCount; ++i) m_events.list[i] = &m_midi[size_t(i)].event;
                call(VST_EFFECT_OPCODE_EVENT, 0, 0, &m_events);
                m_midiCount = 0;
            }
            if (m_in.size() == 1) for (int i = 0; i < m; ++i) m_in[0][size_t(i)] = 0.5f * (L[done + i] + R[done + i]);     // a plugin in mono hears the middle
            else if (m_in.size() >= 2) {
                std::copy(L + done, L + done + m, m_in[0].begin());
                std::copy(R + done, R + done + m, m_in[1].begin());
            }
            if (m_in.size() >= 4) {     // the third and the fourth: a sidechain
                if (sideL) { std::copy(sideL + done, sideL + done + m, m_in[2].begin()); std::copy((sideR ? sideR : sideL) + done, (sideR ? sideR : sideL) + done + m, m_in[3].begin()); }
                else for (size_t c = 2; c < 4; ++c) std::fill(m_in[c].begin(), m_in[c].end(), 0.f);
            }
            if ((m_effect->flags & VST_EFFECT_FLAG_SUPPORTS_FLOAT) && m_effect->process_float) m_effect->process_float(m_effect, m_inputs.data(), m_outputs.data(), m);
            else if (m_effect->process) {       // the oldest ones add their sound to what is there
                for (auto& b : m_out) std::fill(b.begin(), b.end(), 0.f);
                m_effect->process(m_effect, m_inputs.data(), m_outputs.data(), m);
            }
            t_playing = nullptr;
            if (!m_out.empty()) {
                // What is not a number would stay for ever in the effects that come after
                const auto safe = [](float v) { return std::isfinite(v) ? v : 0.f; };
                std::transform(m_out[0].begin(), m_out[0].begin() + m, L + done, safe);
                const auto& right = m_out[m_out.size() > 1 ? 1 : 0];
                std::transform(right.begin(), right.begin() + m, R + done, safe);
                for (const Listener& to : m_listeners) {
                    const size_t c = size_t(to.pair) * 2;
                    if (to.pair < 1 || c >= m_out.size()) continue;
                    const auto& l = m_out[c];
                    const auto& r = m_out[c + 1 < m_out.size() ? c + 1 : c];
                    for (int i = 0; i < m; ++i) { to.left[done + i] += safe(l[size_t(i)]); to.right[done + i] += safe(r[size_t(i)]); }
                }
            }
            done += m;
        }
    }
    QStringList outputs() override {
        QStringList out;
        if (!m_instrument) return out;
        for (int c = 2; c < std::min(m_effect->num_outputs, 128); c += 2) {
            vst_stream_properties_t about[2] {};         // some write more than one
            const bool told = call(VST_EFFECT_OPCODE_OUTPUT_GET_PROPERTIES, c, 0, about) == 1;
            about[0].name[sizeof about[0].name - 1] = 0;
            const QString name = told ? QString::fromUtf8(about[0].name).trimmed() : QString();
            out << (!name.isEmpty() ? name : c + 1 < m_effect->num_outputs ? QStringLiteral("Outputs %1 and %2").arg(c + 1).arg(c + 2) : QStringLiteral("Output %1").arg(c + 1));
        }
        return out;
    }
    int latency() const override { return std::clamp(m_effect->delay, 0, 1 << 20); }

    void allNotesOff() override {
        if (!m_instrument) return;
        std::vector<NoteEvent> offs;
        for (int k = 0; k < 128; ++k) for (int i = 0; i < m_sounding[size_t(k)]; ++i) offs.push_back({ 0, false, k, 0.f, false, 0 });
        if (offs.empty()) return;
        std::array<float, 64> l {}, r {};
        process(l.data(), r.data(), 64, offs, {}, nullptr, nullptr);
    }
    void reset() override {
        const std::lock_guard g(m_busy);
        suspend();
        resume();
    }

    // ---------------------------------------------------------------------------
    // State
    // ---------------------------------------------------------------------------
    QByteArray saveState() override {
        const std::lock_guard g(m_busy);
        applyParameters();
        QByteArray chunk;
        QList<float> values;
        if (m_effect->flags & VST_EFFECT_FLAG_CHUNKS) {
            void* data = nullptr;
            const intptr_t size = call(VST_EFFECT_OPCODE_GET_CHUNK_DATA, 0, 0, &data);
            if (data && size > 0 && size < (intptr_t(1) << 30)) chunk = QByteArray(static_cast<const char*>(data), qsizetype(size));
        }
        if (m_effect->get_parameter) for (int i = 0; i < m_effect->num_params; ++i) values << m_effect->get_parameter(m_effect, uint32_t(i));
        QByteArray out;
        QDataStream s(&out, QIODevice::WriteOnly);
        s.setVersion(QDataStream::Qt_6_0);
        s << kMagic << qint32(m_effect->unique_id) << qint32(call(VST_EFFECT_OPCODE_GET_PROGRAM)) << chunk << values;
        return out;
    }
    void loadState(const QByteArray& state) override {
        QDataStream s(state);
        s.setVersion(QDataStream::Qt_6_0);
        quint32 magic = 0;
        qint32 id = 0, program = 0;
        QByteArray chunk;
        QList<float> values;
        s >> magic >> id;
        if (magic != kMagic || id != m_effect->unique_id) return;       // of another plugin: it could be harmful to this one
        s >> program >> chunk >> values;
        if (s.status() != QDataStream::Ok) return;
        const std::lock_guard g(m_busy);
        t_byHost = true;
        if (program >= 0 && program < m_effect->num_programs) {
            changeProgram(program);
            t_byHost = true;
        }
        if (!chunk.isEmpty() && (m_effect->flags & VST_EFFECT_FLAG_CHUNKS)) call(VST_EFFECT_OPCODE_SET_CHUNK_DATA, 0, chunk.size(), chunk.data());
        // Without data of its own; or for a setting that it did not take back from them (amsynth, when its
        // sound has no name)
        if (m_effect->set_parameter && m_effect->get_parameter)
            for (int i = 0; i < std::min(m_effect->num_params, int32_t(values.size())); ++i)
                if (chunk.isEmpty() || std::abs(m_effect->get_parameter(m_effect, uint32_t(i)) - values[i]) > 1e-3f) m_effect->set_parameter(m_effect, uint32_t(i), values[i]);
        t_byHost = false;
    }

    bool hasEditor() const override { return m_effect->flags & VST_EFFECT_FLAG_EDITOR; }
    void showEditor() override {
        if (!hasEditor()) { QMessageBox::information(nullptr, m_name, QStringLiteral("This plugin has no window of its own: its settings are in Halfstar Studio.")); return; }
        editorWindow()->open();
    }
    EditorWindow* editorWindow() override {
        if (!m_window && hasEditor()) m_window = std::make_unique<Vst2Window>(m_effect, m_name);
        return m_window.get();
    }

    // The notes it plays itself, while it makes its sound
    void plays(const Events& list) {
        if (!m_notesTo || t_playing != m_effect) return;
        for (int i = 0; i < list.count; ++i) {
            const vst_event_t* e = list.list[i];
            if (!e || e->type != VST_EVENT_TYPE_MIDI) continue;
            const auto& data = reinterpret_cast<const vst_event_midi_t*>(e)->midi.data;
            const int status = data[0] & 0xf0, key = data[1] & 0x7f, velocity = data[2] & 0x7f;
            if (status != 0x90 && status != 0x80) continue;
            m_notesTo->push_back({ m_done + std::clamp(e->offset, 0, m_length - 1), status == 0x90 && velocity > 0, key, float(velocity) / 127.f });
        }
    }

    // What the plugin asks, or tells, on any thread
    intptr_t asked(int32_t opcode, int32_t index, int64_t value, float opt) {
        switch (opcode) {
        case VST_HOST_OPCODE_AUTOMATE: if (!t_byHost) edited(unsigned(index), opt, false); return 1;
        case VST_HOST_OPCODE_PARAM_START_EDIT: { const std::lock_guard g(m_exchange); if (!held(unsigned(index))) m_held.push_back(unsigned(index)); return 1; }
        case VST_HOST_OPCODE_PARAM_STOP_EDIT: {
            { const std::lock_guard g(m_exchange); std::erase(m_held, unsigned(index)); }
            if (index >= 0 && index < m_effect->num_params && m_effect->get_parameter) edited(unsigned(index), m_effect->get_parameter(m_effect, uint32_t(index)), true);
            return 1;
        }
        case VST_HOST_OPCODE_REFRESH: if (!t_byHost) { const std::lock_guard g(m_exchange); m_feedback.valuesChanged = true; } return 1;
        case VST_HOST_OPCODE_IO_MODIFIED: { const std::lock_guard g(m_exchange); m_feedback.latencyChanged = true; return 1; }
        case kGetTime: return reinterpret_cast<intptr_t>(&m_time);
        case VST_HOST_OPCODE_GET_SAMPLE_RATE: return intptr_t(m_time.sampleRate);
        case VST_HOST_OPCODE_GET_BLOCK_SIZE: return BLOCK;
        case VST_HOST_OPCODE_GET_EFFECT_DIRECTORY: return reinterpret_cast<intptr_t>(m_folder.constData());
        case VST_HOST_OPCODE_EDITOR_RESIZE: {
            if (!m_window) return 0;
            const auto fit = [w = QPointer<Vst2Window>(m_window.get()), index, value] { if (w) w->fit(index, int(value)); };
            if (QThread::currentThread() == qApp->thread()) fit(); else QMetaObject::invokeMethod(qApp, fit, Qt::QueuedConnection);
            return 1;
        }
        default: return 0;
        }
    }

private:
    static constexpr quint32 kMagic = 0x48535632;       // "HSV2"

    intptr_t call(int32_t opcode, int32_t index = 0, intptr_t value = 0, void* ptr = nullptr, float opt = 0.f) { return m_effect->control(m_effect, opcode, index, value, ptr, opt); }
    void changeProgram(int index) {
        t_byHost = true;
        call(VST_EFFECT_OPCODE_PROGRAM_SET_BEGIN);
        call(VST_EFFECT_OPCODE_SET_PROGRAM, 0, index);
        call(VST_EFFECT_OPCODE_PROGRAM_SET_END);
        t_byHost = false;
    }
    void resume() { call(VST_EFFECT_OPCODE_SUSPEND_RESUME, 0, 1); call(VST_EFFECT_OPCODE_PROCESS_BEGIN); }
    void suspend() { call(VST_EFFECT_OPCODE_PROCESS_END); call(VST_EFFECT_OPCODE_SUSPEND_RESUME, 0, 0); }
    bool held(unsigned id) const { return std::find(m_held.begin(), m_held.end(), id) != m_held.end(); }
    void edited(unsigned id, double value, bool done) {
        if (int(id) >= m_effect->num_params) return;
        const std::lock_guard g(m_exchange);
        for (Edit& e : m_feedback.edits) if (e.id == id) { e.value = value; e.done |= done; return; }
        m_feedback.edits.push_back({ id, value, done });
    }

    void applyParameters() {
        // Taken out of the list first: the plugin may answer while its knobs are turned
        m_applying.clear();
        { const std::lock_guard g(m_exchange); std::swap(m_applying, m_pending); }
        t_byHost = true;
        for (const auto& [id, value] : m_applying) {
            if (id == kWheel) { const int v = std::clamp(int(std::lround(value * 16383)), 0, 16383); addMidi(0xe0, v & 0x7f, v >> 7, 0); }
            else if (id == kModulation) addMidi(0xb0, 1, std::clamp(int(std::lround(value * 127)), 0, 127), 0);
            else if (id == kPressure) addMidi(0xd0, std::clamp(int(std::lround(value * 127)), 0, 127), 0, 0);
            else if (id >= 0 && id < m_effect->num_params && m_effect->set_parameter) m_effect->set_parameter(m_effect, uint32_t(id), float(value));
        }
        t_byHost = false;
    }
    void addMidi(int status, int a, int b, int offset, int cents = 0) {
        if (m_midiCount >= kMaxEvents) return;
        vst_event_midi_t& e = m_midi[size_t(m_midiCount++)];
        std::memset(&e, 0, sizeof e);
        e.event.type = VST_EVENT_TYPE_MIDI;
        e.event.size = int32_t(sizeof e);
        e.event.offset = offset;
        e.midi.data[0] = char(status);
        e.midi.data[1] = char(a);
        e.midi.data[2] = char(b);
        e.midi.tune = int8_t(cents);
    }
    // MIDI knows one note for each key: when two overlap, the first ends where the second begins, and
    // the key is released with the last one
    void addNote(const NoteEvent& e, int offset) {
        const int key = std::clamp(e.key, 0, 127);
        int& count = m_sounding[size_t(key)];
        if (e.on) {
            if (count++ > 0) addMidi(0x80, key, 0, offset);
            addMidi(0x90, key, std::clamp(int(std::lround(e.velocity * 127)), 1, 127), offset, std::clamp(int(std::lround(e.tune * 100)), -64, 63));
        } else if (count > 0 && --count == 0) addMidi(0x80, key, 0, offset);
    }

    vst_effect_t* m_effect;
    QByteArray m_folder;
    QString m_name;
    bool m_instrument = false, m_wasPlaying = false;
    int m_done = 0, m_length = 1;       // the part of the block that is being made
    TimeInfo m_time;
    std::vector<std::vector<float>> m_in, m_out;
    std::vector<float*> m_inputs, m_outputs;
    std::vector<float> m_defaults;
    QStringList m_programs;         // main thread
    Events m_events;
    std::array<vst_event_midi_t, kMaxEvents> m_midi {};
    int m_midiCount = 0;
    std::array<int, 128> m_sounding {};
    std::mutex m_busy;              // the sound on one side, its state as a whole on the other
    std::mutex m_exchange;          // short: the lists below
    std::vector<std::pair<int, double>> m_pending, m_applying;
    std::vector<NoteEvent> m_waiting;
    Feedback m_feedback;
    std::vector<unsigned> m_held;
    std::vector<Edit> m_moving;
    std::unique_ptr<Vst2Window> m_window;
};

namespace {
intptr_t VST_FUNCTION_INTERFACE hostCallback(vst_effect_t* effect, int32_t opcode, int32_t index, int64_t value, const char* ptr, float opt) {
    const auto say = [&](const char* text) { if (ptr) std::memcpy(const_cast<char*>(ptr), text, std::strlen(text) + 1); return intptr_t(ptr != nullptr); };
    switch (opcode) {
    case VST_HOST_OPCODE_VST_VERSION: return VST_VERSION_2_4_0_0;
    case VST_HOST_OPCODE_CURRENT_EFFECT_ID: return t_wanted;
    case VST_HOST_OPCODE_VENDOR_NAME: return say("Halfstar Network");
    case VST_HOST_OPCODE_PRODUCT_NAME: return say("Halfstar Studio");
    case VST_HOST_OPCODE_VENDOR_VERSION: return 1000;
    case VST_HOST_OPCODE_LANGUAGE: return 1;
    case kWantMidi: return 1;
    case VST_HOST_OPCODE_GET_ACTIVE_THREAD: return qApp && QThread::currentThread() == qApp->thread() ? VST_HOST_ACTIVE_THREAD_INTERFACE : VST_HOST_ACTIVE_THREAD_AUDIO;
    case VST_HOST_OPCODE_SUPPORTS:
        for (const char* can : { "sendVstEvents", "sendVstMidiEvent", "sendVstTimeInfo", "sizeWindow", "startStopProcess", "shellCategory", "acceptIOChanges" })
            if (ptr && std::strcmp(ptr, can) == 0) return 1;
        return 0;
    default: break;
    }
    auto* instance = effect ? static_cast<Vst2Instance*>(effect->_unknown_00) : nullptr;
    if (instance && opcode == kPlays && ptr) { instance->plays(*reinterpret_cast<const Events*>(ptr)); return 1; }
    if (instance) return instance->asked(opcode, index, value, opt);
    // Questions of a plugin that is being made, or only looked at
    static TimeInfo rest = [] { TimeInfo t; t.flags = PpqValid | TempoValid | BarsValid | TimeSigValid; return t; }();
    if (opcode == kGetTime) return reinterpret_cast<intptr_t>(&rest);
    if (opcode == VST_HOST_OPCODE_GET_SAMPLE_RATE) return 48000;
    if (opcode == VST_HOST_OPCODE_GET_BLOCK_SIZE) return Vst2Instance::BLOCK;
    return 0;
}
} // namespace

// ---------------------------------------------------------------------------
// Finding them
// ---------------------------------------------------------------------------
QStringList searchPaths() {
    QStringList paths;
#ifdef _WIN32
    const QString chosen = QSettings(QStringLiteral("HKEY_LOCAL_MACHINE\\SOFTWARE\\VST"), QSettings::NativeFormat).value(QStringLiteral("VSTPluginsPath")).toString();
    if (!chosen.isEmpty()) paths << QDir::fromNativeSeparators(chosen);
    paths << "C:/Program Files/VSTPlugins" << "C:/Program Files/Steinberg/VSTPlugins" << "C:/Program Files/Common Files/VST2" << "C:/Program Files/Common Files/Steinberg/VST2";
#else
    paths << "/usr/lib/vst" << "/usr/local/lib/vst" << "/usr/lib/lxvst" << "/usr/local/lib/lxvst" << QDir::homePath() + "/.vst" << QDir::homePath() + "/.lxvst";
#endif
    paths.removeDuplicates();
    return paths;
}

bool isPlugin(const QString& path) { return fileOf(path).endsWith(kSuffix, Qt::CaseInsensitive); }

// Other libraries live in the same folders: they are told by the names of the functions they offer,
// without running anything of theirs
static bool looksLikeOne(const QString& file) {
#ifdef _WIN32
    // Mapped as it is, without what it needs. A 32-bit file is refused here
    const HMODULE module = LoadLibraryExW(QDir::toNativeSeparators(file).toStdWString().c_str(), nullptr, DONT_RESOLVE_DLL_REFERENCES);
    if (!module) return false;
    const bool one = GetProcAddress(module, "VSTPluginMain") || GetProcAddress(module, "main");
    FreeLibrary(module);
    return one;
#else
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly) || f.size() < qint64(sizeof(Elf64_Ehdr))) return false;
    const auto size = quint64(f.size());
    const uchar* data = f.map(0, f.size());
    if (!data) return false;
    const auto read = [&](quint64 at, auto& into) { return at <= size && sizeof into <= size - at && std::memcpy(&into, data + at, sizeof into); };
    Elf64_Ehdr head;
    if (!read(0, head) || std::memcmp(head.e_ident, ELFMAG, SELFMAG) != 0 || head.e_ident[EI_CLASS] != ELFCLASS64) return false;
    for (int i = 0; i < head.e_shnum; ++i) {
        Elf64_Shdr symbols, names;
        if (!read(head.e_shoff + quint64(i) * sizeof symbols, symbols) || symbols.sh_type != SHT_DYNSYM) continue;
        if (!read(head.e_shoff + quint64(symbols.sh_link) * sizeof names, names)) continue;
        for (quint64 at = 0; at + sizeof(Elf64_Sym) <= symbols.sh_size; at += sizeof(Elf64_Sym)) {
            Elf64_Sym symbol;
            if (!read(symbols.sh_offset + at, symbol)) return false;
            if (symbol.st_shndx == SHN_UNDEF || ELF64_ST_TYPE(symbol.st_info) != STT_FUNC) continue;
            for (const char* wanted : { "VSTPluginMain", "main" }) {
                const quint64 name = names.sh_offset + symbol.st_name, length = std::strlen(wanted) + 1;
                if (name <= size && length <= size - name && std::memcmp(data + name, wanted, length) == 0) return true;
            }
        }
    }
    return false;
#endif
}

QList<PluginDescription> describe(const QString& file, QString* error) {
    QList<PluginDescription> out;
    const auto look = [&](const QString& path, const QString& name) {
        vst_effect_t* e = create(path, error);
        if (!e) return 0;
        e->control(e, VST_EFFECT_OPCODE_INITIALIZE, 0, 0, nullptr, 0.f);
        const int category = int(e->control(e, VST_EFFECT_OPCODE_CATEGORY, 0, 0, nullptr, 0.f));
        PluginDescription d;
        d.name = name.isEmpty() ? ask(e, VST_EFFECT_OPCODE_EFFECT_NAME) : name;
        if (d.name.isEmpty()) d.name = ask(e, VST_EFFECT_OPCODE_PRODUCT_NAME);
        if (d.name.isEmpty()) d.name = QFileInfo(file).completeBaseName();
        d.vendor = ask(e, VST_EFFECT_OPCODE_VENDOR_NAME);
        d.path = path;
        d.format = QStringLiteral("VST2");
        d.instrument = isInstrumentEffect(e);
        // A shell: many plugins in one file
        std::vector<std::pair<int32_t, QString>> inside;
        if (category == VST_EFFECT_CATEGORY_CONTAINER && name.isEmpty())
            while (inside.size() < 1000) {
                char text[512] = {};
                const auto id = int32_t(e->control(e, VST_EFFECT_OPCODE_CONTAINER_NEXT_EFFECT_ID, 0, 0, text, 0.f));
                text[sizeof text - 1] = 0;
                if (!id || !text[0]) break;
                inside.push_back({ id, QString::fromUtf8(text).trimmed() });
            }
        e->control(e, VST_EFFECT_OPCODE_DESTROY, 0, 0, nullptr, 0.f);
        t_wanted = 0;
        if (category != VST_EFFECT_CATEGORY_CONTAINER) out.push_back(d);
        for (const auto& [id, title] : inside) {
            PluginDescription one = d;
            one.name = title;
            one.path = file + QLatin1Char('#') + QString::number(id);
            // Each one is made to know if it plays notes
            if (vst_effect_t* i = create(one.path, nullptr)) {
                i->control(i, VST_EFFECT_OPCODE_INITIALIZE, 0, 0, nullptr, 0.f);
                one.instrument = isInstrumentEffect(i);
                i->control(i, VST_EFFECT_OPCODE_DESTROY, 0, 0, nullptr, 0.f);
                out.push_back(one);
            }
            t_wanted = 0;
        }
        return 1;
    };
    look(file, {});
    return out;
}

QList<PluginDescription> scan() {
    QSettings s;
    // The application stopped while this file was being looked at: never again, until it changes
    if (const QString guilty = s.value(QStringLiteral("vst2/looking")).toString(); !guilty.isEmpty()) {
        QVariantMap refused = s.value(QStringLiteral("vst2/refused")).toMap();
        refused[guilty] = QFileInfo(guilty).lastModified().toSecsSinceEpoch();
        s.setValue(QStringLiteral("vst2/refused"), refused);
        s.remove(QStringLiteral("vst2/looking"));
    }
    const QVariantMap refused = s.value(QStringLiteral("vst2/refused")).toMap(), known = s.value(QStringLiteral("vst2/known")).toMap();
    QVariantMap now;
    QList<PluginDescription> list;
    QStringList folders = searchPaths(), seen;
    for (const QString& f : s.value(QStringLiteral("vst3/folders")).toStringList()) if (!f.isEmpty() && !folders.contains(f)) folders << f;       // those the user added
    for (const QString& root : folders) {
        QDirIterator it(root, { QLatin1Char('*') + kSuffix }, QDir::Files, QDirIterator::Subdirectories | QDirIterator::FollowSymlinks);
        while (it.hasNext()) {
            const QString file = it.next();
            if (file.contains(QStringLiteral(".vst3/")) || seen.contains(file)) continue;
            seen << file;
            const qint64 stamp = QFileInfo(file).lastModified().toSecsSinceEpoch();
            if (refused.value(file).toLongLong() == stamp && refused.contains(file)) continue;
            QVariantMap entry = known.value(file).toMap();
            if (entry.value(QStringLiteral("stamp")).toLongLong() != stamp) {
                QVariantList found;
                if (looksLikeOne(file)) {
                    s.setValue(QStringLiteral("vst2/looking"), file);
                    s.sync();
                    for (const PluginDescription& d : describe(file, nullptr)) found << QVariantMap { { "name", d.name }, { "vendor", d.vendor }, { "path", d.path }, { "instrument", d.instrument } };
                    s.remove(QStringLiteral("vst2/looking"));
                    s.sync();
                }
                entry = { { "stamp", stamp }, { "found", found } };
            }
            now[file] = entry;
            for (const QVariant& v : entry.value(QStringLiteral("found")).toList()) {
                const QVariantMap m = v.toMap();
                list << PluginDescription { m["name"].toString(), m["vendor"].toString(), m["path"].toString(), m["instrument"].toBool(), QStringLiteral("VST2") };
            }
        }
    }
    s.setValue(QStringLiteral("vst2/known"), now);
    return list;
}

std::unique_ptr<PluginInstance> load(const QString& path, float sampleRate, int, QString* error) {
    if (!QFileInfo::exists(fileOf(path))) { if (error) *error = QStringLiteral("The plugin is not there any more: %1").arg(fileOf(path)); return nullptr; }
    vst_effect_t* e = create(path, error);
    return e ? std::make_unique<Vst2Instance>(e, path, sampleRate) : nullptr;
}

} // namespace halfstar::vst2

#endif
