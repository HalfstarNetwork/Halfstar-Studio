#include "AudioEngine.h"
#include "vst/PluginGuard.h"
#include "core/Turns.h"
#include "core/Warp.h"
#include "DrumPads.h"
#include "VoiceTag.h"
#include "SoundBankInstrument.h"
#include "core/Pads.h"
#include "core/PluginManager.h"
#include "core/Takes.h"
#include <limits>

#include "miniaudio.h"

#include <chrono>

#include <QFileInfo>
#include <QDateTime>
#include <QSettings>
#include <set>
#include <QDir>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTimer>
#include <cmath>
#include <cstring>

#include "core/AudioCuts.h"
#include "core/Arranging.h"
#include "core/Automation.h"
#include "core/Extensions.h"

namespace halfstar {

using namespace dsp;

static void maPlaybackCallback(ma_device* dev, void* out, const void*, ma_uint32 frames) {
    static_cast<AudioEngine*>(dev->pUserData)->audioCallback(static_cast<float*>(out), int(frames));
}

static void maCaptureCallback(ma_device* dev, void*, const void* in, ma_uint32 frames) {
    static_cast<AudioEngine*>(dev->pUserData)->captureCallback(static_cast<const float*>(in), int(frames));
}

static void maNotification(const ma_device_notification* n) {
    if (n->type == ma_device_notification_type_stopped) static_cast<AudioEngine*>(n->pDevice->pUserData)->outputStopped();
}

AudioEngine::AudioEngine(Project& project, QObject* parent) : QObject(parent), m_project(project) {
    m_sounding.reserve(1024);   // never grows on the audio thread
    m_rolls.reserve(64);
    m_log.reserve(5120);
    m_played.reserve(1024);
    m_project.automated.reserve(256);
    m_bus.resize(MAX_TRACKS);
    m_slotOut.resize(MAX_TRACKS);
    m_slotTracks.reserve(MAX_TRACKS);
    for (auto& t : m_bus) for (auto& b : t) b.assign(SUB_BLOCK, 0.f);
    for (auto& t : m_slotOut) for (auto& b : t) b.assign(SUB_BLOCK, 0.f);
    m_tmpL.assign(MAX_BLOCK, 0.f);
    m_tmpR.assign(MAX_BLOCK, 0.f);
    for (auto& p : m_peaks) { p[0] = 0; p[1] = 0; }
    auto* poll = new QTimer(this);
    connect(poll, &QTimer::timeout, this, &AudioEngine::pollPlugins);
    connect(poll, &QTimer::timeout, this, &AudioEngine::watchOutput);
    poll->start(30);
}

AudioEngine::~AudioEngine() {
    shutdown();
    m_previewJobs.clear();
    m_previewJobs.waitForDone();
}

static QStringList deviceNames(bool capture) {
    QStringList list;
    ma_context ctx;
    if (ma_context_init(nullptr, 0, nullptr, &ctx) != MA_SUCCESS) return list;
    ma_device_info *outs = nullptr, *ins = nullptr;
    ma_uint32 outCount = 0, inCount = 0;
    if (ma_context_get_devices(&ctx, &outs, &outCount, &ins, &inCount) == MA_SUCCESS)
        for (ma_uint32 i = 0; i < (capture ? inCount : outCount); ++i) list << QString::fromUtf8((capture ? ins : outs)[i].name);
    ma_context_uninit(&ctx);
    return list;
}

// The device chosen in the settings; false: it is not there (or none was chosen), use the default one
static bool findDevice(const QString& name, bool capture, ma_device_id* id) {
    ma_context ctx;
    if (name.isEmpty() || ma_context_init(nullptr, 0, nullptr, &ctx) != MA_SUCCESS) return false;
    ma_device_info *outs = nullptr, *ins = nullptr;
    ma_uint32 outCount = 0, inCount = 0;
    bool found = false;
    if (ma_context_get_devices(&ctx, &outs, &outCount, &ins, &inCount) == MA_SUCCESS)
        for (ma_uint32 i = 0; i < (capture ? inCount : outCount) && !found; ++i)
            if (const auto& d = (capture ? ins : outs)[i]; QString::fromUtf8(d.name) == name) { *id = d.id; found = true; }
    ma_context_uninit(&ctx);
    return found;
}

QStringList AudioEngine::outputDevices() { return deviceNames(false); }
QStringList AudioEngine::inputDevices() { return deviceNames(true); }

int AudioEngine::inputCount() const {
    if (hasInput()) return std::clamp(m_inputChannels.load(), 2, 64);
    ma_device_id id {};
    const bool chosen = findDevice(QSettings().value("audio/input").toString(), true, &id);
    ma_context ctx;
    if (ma_context_init(nullptr, 0, nullptr, &ctx) != MA_SUCCESS) return 2;
    ma_device_info info {};
    int count = 0;
    if (ma_context_get_device_info(&ctx, ma_device_type_capture, chosen ? &id : nullptr, &info) == MA_SUCCESS)
        for (ma_uint32 i = 0; i < info.nativeDataFormatCount; ++i) count = std::max(count, int(info.nativeDataFormats[i].channels));
    ma_context_uninit(&ctx);
    return std::clamp(count, 2, 64);
}

void AudioEngine::inputChanged() {
    if (!m_recordArmed || m_recording) return;
    closeCapture();
    if (needsMicrophone()) openCapture();
}

bool AudioEngine::start(QString* error) {
    if (m_device) return true;
    // Output only. Full-duplex devices are avoided on purpose: opening output and
    // microphone together crashes inside WASAPI on some machines (e.g. no mic).
    // The microphone gets its own device, opened only when recording is armed.
    QSettings settings;
    const QString wanted = settings.value("audio/device").toString();
    m_bufferSize = std::clamp(settings.value("audio/buffer", 256).toInt(), 64, 4096);
    const ma_uint32 rate = ma_uint32(settings.value("audio/rate", 48000).toInt());
    setCoresFromSettings();
    setClickFromSettings();

    // Look up the chosen output device by name (empty = system default)
    ma_device_id chosenId {};
    const bool haveId = findDevice(wanted, false, &chosenId);

    m_closing = m_outputLost = false;
    m_device = new ma_device;
    ma_device_config cfg = ma_device_config_init(ma_device_type_playback);
    cfg.playback.format = ma_format_f32;
    cfg.playback.channels = 2;
    cfg.playback.pDeviceID = haveId ? &chosenId : nullptr;
    cfg.sampleRate = rate;
    cfg.periodSizeInFrames = ma_uint32(m_bufferSize);
    cfg.dataCallback = maPlaybackCallback;
    cfg.notificationCallback = maNotification;
    cfg.pUserData = this;
    cfg.performanceProfile = ma_performance_profile_low_latency;
    if (ma_device_init(nullptr, &cfg, m_device) == MA_SUCCESS) {
        m_sr = float(m_device->sampleRate);
        m_deviceName = QString::fromUtf8(m_device->playback.name);
        SampleCache::instance().setSampleRate(m_sr);
        m_syncedVersion = 0;
        syncRuntime();
        if (ma_device_start(m_device) == MA_SUCCESS) return true;
        m_closing = true;
        ma_device_uninit(m_device);
    }
    delete m_device;
    m_device = nullptr;
    if (error) *error = QStringLiteral("No audio output available.");
    // No sound card: still prepare the engine so export works
    prepareOffline(m_sr);
    return false;
}

bool AudioEngine::openCapture() {
    if (m_captureDevice) return true;
    m_captureDevice = new ma_device;
    ma_device_config cfg = ma_device_config_init(ma_device_type_capture);
    ma_device_id chosenId {};
    if (findDevice(QSettings().value("audio/input").toString(), true, &chosenId)) cfg.capture.pDeviceID = &chosenId;
    cfg.capture.format = ma_format_f32;
    cfg.capture.channels = 0;       // all its inputs, as they are
    cfg.sampleRate = ma_uint32(m_sr);
    cfg.periodSizeInFrames = 256;
    cfg.dataCallback = maCaptureCallback;
    cfg.pUserData = this;
    if (ma_device_init(nullptr, &cfg, m_captureDevice) == MA_SUCCESS) {
        m_inputChannels = int(m_captureDevice->capture.channels);
        if (ma_device_start(m_captureDevice) == MA_SUCCESS) return true;
        ma_device_uninit(m_captureDevice);
    }
    delete m_captureDevice;
    m_captureDevice = nullptr;
    m_inputChannels = 0;
    return false;
}

void AudioEngine::closeCapture() {
    if (!m_captureDevice) return;
    ma_device_uninit(m_captureDevice);
    delete m_captureDevice;
    m_captureDevice = nullptr;
    m_inputChannels = 0;
    m_inputPeak = 0.f;
}

bool AudioEngine::restart(QString* error) {
    const bool wasPlaying = isPlaying();
    if (wasPlaying) stop();
    shutdown();
    const bool ok = start(error);
    if (m_recordArmed && needsMicrophone()) openCapture();       // the microphone was closed too
    return ok;
}

void AudioEngine::setCores(int count, bool always) {
    auto g = m_project.lock();      // no block is being rendered
    m_workers.resize(std::max(1, count) - 1);
    m_alwaysShare = always;
}

void AudioEngine::setCoresFromSettings() { setCores(QSettings().value("audio/cores", true).toBool() ? Workers::recommended() + 1 : 1); }

void AudioEngine::prepareOffline(float sampleRate) {
    m_sr = sampleRate;
    SampleCache::instance().setSampleRate(m_sr);
    m_syncedVersion = 0;
    syncRuntime();
}

void AudioEngine::shutdown() {
    closeCapture();
    m_withoutOutput = 0;
    if (!m_device) return;
    m_closing = true;
    ma_device_uninit(m_device);
    delete m_device;
    m_device = nullptr;
}

void AudioEngine::outputStopped() { if (!m_closing) m_outputLost = true; }

void AudioEngine::watchOutput() {
    if (m_exporting) return;
    if (m_outputLost.exchange(false)) {
        // What was being recorded is kept, and the song goes on with the card that is there
        const double at = m_position;
        const bool played = m_playing && !m_recording;
        restart();
        if (m_device && played) { setPosition(at); play(); }
        m_withoutOutput = m_device ? 0 : 1;
        emit outputLost(m_device ? m_deviceName : QString());
    } else if (m_withoutOutput > 0 && ++m_withoutOutput % 100 == 0 && !outputDevices().isEmpty()) {     // every three seconds
        const int waited = m_withoutOutput;
        if (restart()) emit outputBack(m_deviceName);
        else m_withoutOutput = waited;
    }
}

QString AudioEngine::recordingsDir() const {
    if (!m_recordingsDir.isEmpty()) { QDir().mkpath(m_recordingsDir); return m_recordingsDir; }
    QString d = QStandardPaths::writableLocation(QStandardPaths::MusicLocation) + "/Halfstar Studio/Recordings";
    QDir().mkpath(d);
    return d;
}

// ---------------------------------------------------------------------------
// Transport
// ---------------------------------------------------------------------------
// While a song is exported the interface still answers, and the export is what plays: the transport waits
void AudioEngine::play() {
    if (m_playing || m_exporting) return;
    refreshInputs();        // tracks may be gone, or have another input
    auto g = m_project.lock();
    // Start inside the loop section when looping
    if (!m_liveOn && m_project.looping && (m_position < m_project.loopStart || m_position >= m_project.loopEnd))
        m_position = double(m_project.loopStart);
    if (m_recordArmed && canRecord()) {
        std::lock_guard r(m_recMutex);
        for (auto& t : m_takings) { for (auto* side : { &t->l, &t->r }) side->clear(); t->peaks.clear(); }
        m_recordStartTick = m_position.load();
        m_recordFrom = m_project.loopStart;
        m_recordTo = std::max(m_project.loopStart + m_project.meter.barTicks(), m_project.loopEnd);
        m_recordWraps = 0;
        m_punchOver = false;
        m_punching = !m_liveOn && QSettings().value("recording/punch", false).toBool();
        if (m_punching) {
            m_recordTo = std::max(m_project.loopStart + 1, m_project.loopEnd);
            m_punchTracks.clear();
            for (const auto& t : m_takings) m_punchTracks.push_back(t->track);
            if (m_notesTrack) m_punchTracks.push_back(m_notesTrack);
            const int before = std::clamp(QSettings().value("recording/punchBars", 2).toInt(), 1, 8) * m_project.meter.barTicks();
            m_position = m_recordStartTick = std::max(0, m_recordFrom - before);
        }
        // The bars heard before the section are a count-in
        const bool lead = m_punching && m_recordStartTick < m_recordFrom;
        if (!lead && m_click.countIn > 0) m_countIn = int(m_sr * 60.0 / m_project.tempoAt(m_position.load()) * m_click.countIn * m_project.meter.barTicks() / PPQ);
        else m_recording = true;
    }
    m_loudness.reset();
    m_loudShort = m_loudSong = m_loudPeak = Loudness::SILENCE;
    ++m_pass;
    m_loops = 0;
    for (SlotGain& s : m_gains) { s.held = s.outWait = -1; s.waits.fill(-1); }       // nothing is heard yet: straight to the right delay
    m_since = m_position;
    m_looped = false;
    {
        std::lock_guard live(m_liveMutex);
        m_played.clear();
        m_clock = {};
        m_clock.from = m_position;
    }
    m_playing = true;
    emit transportChanged();
}

void AudioEngine::stop() {
    if (m_exporting) return;
    {
        auto g = m_project.lock();
        const bool wasPlaying = m_playing.exchange(false);
        m_countIn = 0;
        allNotesOff();
        automation::release(m_project);
        endLive();
        if (m_punching && wasPlaying) m_position = double(m_recordFrom);    // to hear it at once
        // Second stop: back to the start of the loop section (or the song)
        if (!wasPlaying) m_position = m_project.looping ? double(m_project.loopStart) : 0.0;
        // and silence, whatever still rings: an echo that is held, a plugin that lost the end of a note
        if (!wasPlaying) silence();
    }
    if (m_recording.exchange(false)) {
        finishRecording();
        if (!m_recordArmed) { setTakings({}); closeCapture(); }     // it was turned off meanwhile
    }
    { auto g = m_project.lock(); m_punching = false; m_punchOver = false; }
    emit transportChanged();
}

void AudioEngine::setPosition(double ticks) {
    if (m_exporting) return;
    auto g = m_project.lock();
    endLive();
    m_since = m_position = std::max(0.0, ticks);
    m_looped = false;
    allNotesOff();
    emit transportChanged();
}

void AudioEngine::setRecordArmed(bool on, int trackId) {
    m_recordArmed = on;
    {
        auto g = m_project.lock();
        const Track* t = on ? m_project.track(trackId) : nullptr;
        m_notesArmed = t && t->isInstrument();
        m_notesTrack = m_notesArmed ? trackId : 0;
    }
    if (!m_recording) setTakings(on ? std::vector<int> { trackId } : std::vector<int> {});
    if (on && needsMicrophone()) openCapture();
    else if (!m_recording) closeCapture();
}

void AudioEngine::refreshInputs() {
    if (!m_recordArmed || m_recording) return;
    const bool needed = needsMicrophone();
    setTakings(recordTracks());
    if (needsMicrophone() == needed) return;
    if (needed) closeCapture(); else openCapture();
}

bool AudioEngine::needsMicrophone() const { return std::any_of(m_takings.begin(), m_takings.end(), [](const auto& t) { return !t->source; }); }
bool AudioEngine::canRecord() const { return hasInput() || m_notesArmed || std::any_of(m_takings.begin(), m_takings.end(), [](const auto& t) { return t->source; }); }

std::vector<int> AudioEngine::recordTracks() const {
    std::vector<int> ids;
    for (const auto& t : m_takings) ids.push_back(t->track);
    return ids;
}

bool AudioEngine::isRecordedOn(int trackId) const {
    return m_recordArmed && std::any_of(m_takings.begin(), m_takings.end(), [&](const auto& t) { return t->track == trackId; });
}

bool AudioEngine::recordOn(int trackId, bool on) {
    if (!m_recordArmed || m_recording || countingIn()) return false;
    auto ids = recordTracks();
    std::erase(ids, trackId);
    if (on) {
        std::erase(ids, 0);     // no other one has to be made
        ids.push_back(trackId);
    }
    const bool needed = needsMicrophone();
    setTakings(std::move(ids));
    if (needsMicrophone() != needed) { if (needed) closeCapture(); else openCapture(); }
    return true;
}

void AudioEngine::setTakings(std::vector<int> tracks) {
    auto g = m_project.lock();
    std::erase_if(tracks, [&](int id) { const Track* t = m_project.track(id); return !t || t->kind != TrackKind::Audio; });
    if (tracks.empty() && m_recordArmed && !m_notesArmed) tracks.push_back(0);
    std::vector<std::unique_ptr<Taking>> next;
    for (const int id : tracks) {
        auto old = std::find_if(m_takings.begin(), m_takings.end(), [&](const auto& t) { return t && t->track == id; });
        auto taking = old != m_takings.end() ? nullptr : std::make_unique<Taking>();
        const Track* t = m_project.track(id);
        std::lock_guard r(m_recMutex);
        if (old != m_takings.end()) taking = std::move(*old);
        taking->track = id;
        taking->input = t ? t->input : 0;
        taking->source = t && t->source != id && (t->source < 0 || m_project.track(t->source)) ? t->source : 0;
        next.push_back(std::move(taking));
        if (old != m_takings.end()) m_takings.erase(old);
    }
    std::lock_guard r(m_recMutex);
    m_takings.swap(next);
}

bool AudioEngine::monitorHowled() {
    bool any = false;
    for (auto& t : m_takings) any |= t->live.howled();
    return any;
}

double AudioEngine::monitorDelayMs() const {
    double seconds = m_takings.empty() ? 0.0 : double(m_takings.front()->live.delay(m_sr));
    if (m_device && m_device->playback.internalSampleRate > 0) seconds += double(m_device->playback.internalPeriodSizeInFrames) * m_device->playback.internalPeriods / m_device->playback.internalSampleRate;
    if (m_captureDevice && m_captureDevice->capture.internalSampleRate > 0) seconds += double(m_captureDevice->capture.internalPeriodSizeInFrames) / m_captureDevice->capture.internalSampleRate;
    { auto g = m_project.lock(); seconds += m_routing.departure(0) / double(m_sr); }
    return seconds * 1000;
}

int AudioEngine::lateness(const QString& param) const {
    if (m_routing.passed(0) <= 0) return 0;         // the last of all
    const auto parts = QStringView(param).split(QLatin1Char('/'));
    if (parts.size() < 3) return 0;
    const int id = parts[1].toInt(), slot = slotOf(id);
    if (slot < 0) return 0;
    if (parts[0] == QLatin1String("tr")) {
        const bool mix = parts[2] == QLatin1String("vol") || parts[2] == QLatin1String("pan") || parts[2] == QLatin1String("send");
        return mix ? m_routing.passed(slot) : 0;    // what an instrument plays begins with it
    }
    if (parts[0] != QLatin1String("fx")) return 0;
    int late = m_routing.passed(slot);
    const Track* t = m_project.track(id);
    if (!t || m_frozen.count(id)) return late;
    // Without this effect and those after it
    const int uid = parts[2].toInt();
    bool after = false;
    for (const EffectSlot& e : t->effects) {
        after |= e.uid == uid;
        if (const EffectRT* rt = after && !e.bypass ? effectOf(e) : nullptr) late -= rt->latency;
    }
    return std::max(0, late);
}

double AudioEngine::heardAt(const QString& param, double tick) const {
    const int late = lateness(param);
    if (!late) return tick;
    const double at = tick - late * m_tempo.bpmAt(tick) * PPQ / (60.0 * m_sr);
    if (at >= m_since) return at;
    // What was played just before the loop came back is still on its way
    return m_looped ? std::max(m_since, at + std::max(m_project.meter.barTicks(), m_project.loopEnd - m_project.loopStart)) : m_since;
}

int AudioEngine::recordingDelay() const {
    double samples;
    { auto g = m_project.lock(); samples = m_routing.departure(0); }
    if (m_device && m_device->playback.internalSampleRate > 0)
        samples += double(m_device->playback.internalPeriodSizeInFrames) * m_device->playback.internalPeriods * m_sr / m_device->playback.internalSampleRate;
    if (m_captureDevice && m_captureDevice->capture.internalSampleRate > 0)
        samples += double(m_captureDevice->capture.internalPeriodSizeInFrames) * m_sr / m_captureDevice->capture.internalSampleRate;
    samples += QSettings().value("recording/correctionMs", 0).toDouble() * 0.001 * m_sr;
    return int(std::clamp(samples, 0.0, double(m_sr)));
}

int AudioEngine::lateness(const Taking& taking) const {
    if (!taking.source) return recordingDelay();
    auto g = m_project.lock();
    return taking.source == Track::THE_SONG ? m_routing.arrival(0) : m_routing.departure(taking.source == Track::THE_MASTER ? 0 : std::max(0, slotOf(taking.source)));
}

bool AudioEngine::isTaping(int trackId) const {
    return m_taping && std::any_of(m_takings.begin(), m_takings.end(), [&](const auto& t) { return t->source && t->track == trackId; });
}

void AudioEngine::takeFrom(int source, const float* L, const float* R, int n) {
    if (m_taping) for (auto& t : m_takings) if (t->source == source) { t->l.write(L, n); t->r.write(R, n); t->peaks.write(L, R, n, m_position, m_sr); }
}

std::vector<LivePeaks::Peak> AudioEngine::recordedNow(int trackId) const {
    if (!m_recording) return {};
    for (const auto& t : m_takings) if (t->track == trackId) {
        auto all = t->peaks.pass();
        if (m_punching) std::erase_if(all, [this](const auto& p) { return p.tick < m_recordFrom || p.tick > m_recordTo; });     // the bars before are not kept
        return all;
    }
    return {};
}

void AudioEngine::finishRecording() {
    const QString when = QDateTime::currentDateTime().toString("yyyy-MM-dd HH-mm-ss");
    int first = 0;
    m_heardNothing = false;
    for (auto& taking : m_takings) {
        QString name = QStringLiteral("Vocal");
        if (m_takings.size() > 1 || taking->source) {
            auto g = m_project.lock();
            // Tracks may have the same name
            if (const Track* t = m_project.track(taking->track)) name = QStringLiteral("%1 %2").arg(m_project.trackNumber(t->id)).arg(QString(t->name).replace(QRegularExpression(QStringLiteral("[^\\w -]"), QRegularExpression::UseUnicodePropertiesOption), QStringLiteral("_")).left(60));
        }
        const int clip = finishTaking(*taking, QStringLiteral("%1 %2.wav").arg(name, when));
        if (!first) first = clip;
    }
    if (!first) return;
    syncRuntime();
    emit recordingFinished(first);
}

int AudioEngine::finishTaking(Taking& taking, const QString& name) {
    std::vector<float> L, R;
    {
        std::lock_guard r(m_recMutex);
        L = taking.l.take();
        R = taking.r.take();
    }
    TempoMap map;
    { auto g = m_project.lock(); map = m_project.tempoMap(); }
    // The singer follows what comes out of the speakers, which is late, and the microphone adds
    // its own delay: without them the take falls where it was sung. The clip then starts on a
    // whole tick, to the sample.
    const double startTick = std::ceil(m_recordStartTick - 1e-6);
    // A track that is wanted before the others is recorded before them: `late` is then below zero
    const long late = lateness(taking) + std::lround(std::max(0.0, map.secondsBetween(m_recordStartTick, startTick)) * m_sr);
    for (auto* side : { &L, &R }) {
        if (late >= 0) side->erase(side->begin(), side->begin() + std::min<std::ptrdiff_t>(std::ptrdiff_t(side->size()), late));
        else side->insert(side->begin(), size_t(-late), 0.f);
    }
    if (L.size() < size_t(m_sr * 0.2f)) return 0;
    // The microphone was already on: the file begins and ends softly. The studio starts from
    // silence, and its first kick is kept whole
    for (size_t i = 0, fade = size_t(m_sr * 0.003f); i < fade; ++i) {
        const float g = float(i) / float(fade);
        for (auto* side : { &L, &R }) {
            if (!taking.source) (*side)[i] *= g;
            (*side)[side->size() - 1 - i] *= g;
        }
    }
    // One microphone on a stereo sound card is heard on one side only: put it in the middle
    const auto silent = [](const std::vector<float>& x) { return std::all_of(x.begin(), x.end(), [](float v) { return std::abs(v) < 0.0003f; }); };    // -70 dB
    if (!taking.source && silent(L) && silent(R)) m_heardNothing = true;
    const auto power = [](const std::vector<float>& x) { double sum = 0; for (const float v : x) sum += double(v) * v; return sum; };
    if (const double l = power(L), r = power(R); !taking.source && std::min(l, r) < std::max(l, r) * 1e-5) (l > r ? R : L) = l > r ? L : R;

    QString path = recordingsDir() + "/" + name;
    // Two takes in the same second are two files
    for (int n = 2; QFileInfo::exists(path); ++n) path = QStringLiteral("%1/%2 %3.wav").arg(recordingsDir(), name.chopped(4)).arg(n);
    QString error;
    // Before the master a song may well be over 0 dB: nothing of it is cut
    if (!SampleCache::writeWav(path, L.data(), R.data(), int(L.size()), int(m_sr), taking.source ? 32 : 24, &error)) {
        emit recordingFailed(error);
        return 0;
    }
    auto g = m_project.lock();
    const Track* t = m_project.track(taking.track);
    if (!t || t->kind != TrackKind::Audio) taking.track = m_project.addTrack(TrackKind::Audio, InstrumentType::Sampler, QStringLiteral("Vocals")).id;
    const takes::Recording made { path, int(startTick), map.after(startTick, double(L.size()) / m_sr) - startTick, m_recordFrom, m_recordTo, m_recordWraps.load() };
    return m_punching ? takes::punch(m_project, taking.track, made) : takes::place(m_project, taking.track, made);
}

// ---------------------------------------------------------------------------
// Live playing / preview
// ---------------------------------------------------------------------------
AudioEngine::Heard AudioEngine::heardNow(double wall) const {
    const auto& c = m_clock;
    Heard h { c.tick + (wall - c.wall - c.late) * c.perSecond, c.loops, false };
    if (c.before > 0) { h.tick -= c.before; h.early = true; return h; }
    if (c.loopLength <= 0) return h;
    // Just after the loop started again, its end is still heard
    if (h.tick < c.loopStart && h.loops > 0) { h.tick += c.loopLength; --h.loops; }
    else if (h.tick >= c.loopStart + c.loopLength) { h.tick -= c.loopLength; ++h.loops; }
    return h;
}

std::vector<AudioEngine::PlayedNote> AudioEngine::takePlayed(bool all) {
    std::lock_guard g(m_liveMutex);
    std::vector<PlayedNote> over;
    for (PlayedNote& n : m_played) {
        if (n.end < 0 && all) {
            const Heard h = heardNow(std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count());
            n.end = std::max(n.start + 1, h.tick + (h.loops - n.pass) * m_clock.loopLength);
        }
        if (n.end >= 0) over.push_back(n);
    }
    std::erase_if(m_played, [](const PlayedNote& n) { return n.end >= 0; });
    return over;
}

void AudioEngine::liveNote(int trackId, int key, float velocity, bool on, bool played) {
    using Clock = std::chrono::steady_clock;
    const double now = std::chrono::duration<double>(Clock::now().time_since_epoch()).count();
    std::lock_guard g(m_liveMutex);
    const auto down = std::find(m_liveDown.begin(), m_liveDown.end(), std::pair(trackId, key));
    if (on) {
        // Struck again before it was let go (two keyboards, the mouse): it ends first
        if (down != m_liveDown.end()) m_live.push_back({ trackId, key, 0.f, false });
        else m_liveDown.push_back({ trackId, key });
    } else if (down != m_liveDown.end()) m_liveDown.erase(down);
    else if (const auto other = std::find_if(m_liveDown.begin(), m_liveDown.end(), [&](const auto& d) { return d.second == key; }); other != m_liveDown.end()) {
        // Another track was selected while the key was down: it ends where it sounds
        trackId = other->first;
        m_liveDown.erase(other);
    }
    std::erase_if(m_rolls, [&](const Roll& r) { return r.track == trackId && r.key == key; });
    if (on && played && m_repeatTicks > 0 && m_rolls.size() < m_rolls.capacity()) {
        m_rolls.push_back({ trackId, key, velocity });      // struck, written down and recorded by rollNotes
        return;
    }
    m_live.push_back({ trackId, key, velocity, on });
    for (auto it = m_log.rbegin(); it != m_log.rend(); ++it)
        if (it->end < 0 && it->track == trackId && it->key == key) { it->end = now; break; }
    if (!m_played.empty() || (on && played && m_playing && (m_recordArmed || m_notesAlways))) {
        const Heard h = heardNow(now);
        for (PlayedNote& p : m_played) if (p.end < 0 && p.track == trackId && p.key == key) p.end = std::max(p.start + 1, h.tick + (h.loops - p.pass) * m_clock.loopLength);
        // The first note often comes a little before the first beat
        const bool first = h.early || (h.loops == 0 && h.tick < m_clock.from);
        if (on && played && m_playing && (m_recordArmed || m_notesAlways) && m_clock.wall >= 0 && (!first || m_clock.from - h.tick < PPQ / 3.0))
            m_played.push_back({ trackId, key, velocity, first ? m_clock.from : h.tick, -1, h.loops });
    }
    if (!on) return;
    if (m_log.size() >= 4096) m_log.erase(m_log.begin(), m_log.begin() + 1024);
    m_log.push_back({ trackId, key, velocity, now, -1 });
}

void AudioEngine::setNoteRepeat(int ticks) {
    std::lock_guard g(m_liveMutex);
    m_repeatTicks = std::max(0, ticks);
    if (ticks > 0) return;
    for (const Roll& r : m_rolls) m_live.push_back({ r.track, r.key, 0.f, false });
    m_rolls.clear();
}

void AudioEngine::pressRepeat(int key, float strength) {
    // A finger that barely rests on a pad does not silence it
    std::lock_guard g(m_liveMutex);
    for (Roll& r : m_rolls) if (key < 0 || r.key == key) r.velocity = std::clamp(strength, 0.1f, 1.f);
}

void AudioEngine::rollNotes(int n, double ticksPerSample, bool running) {
    const int step = m_repeatTicks;
    std::lock_guard g(m_liveMutex);
    if (m_rolls.empty() || step <= 0 || ticksPerSample <= 0) return;
    const double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(), every = step / ticksPerSample;
    const auto send = [&](const Roll& r, int at, bool on) {
        for (auto& [id, rt] : m_instruments) if (plays(id, *rt, r.track)) rt->events.push_back({ at, on, r.key, on ? r.velocity : 0.f, false, -1000 - r.key, true });
    };
    const auto release = [&](Roll& r, int before) {
        if (r.end >= 0 && r.end < before) { send(r, std::clamp(int(r.end), 0, n - 1), false); r.end = -1; }
    };
    // tick: where it is in the song, below 0 without one
    const auto strike = [&](Roll& r, int at, double tick, int pass) {
        release(r, at);
        if (r.end >= 0) { send(r, at, false); r.end = -1; }
        send(r, at, true);
        r.fresh = false;
        r.end = at + every * 0.5;
        r.next = at + every;
        const double when = now + at / double(m_sr);
        if (m_log.size() >= 4096) m_log.erase(m_log.begin(), m_log.begin() + 1024);
        m_log.push_back({ r.track, r.key, r.velocity, when, when + every * 0.5 / m_sr });
        if (tick >= m_clock.from && (m_recordArmed || m_notesAlways) && m_played.size() < m_played.capacity()) m_played.push_back({ r.track, r.key, r.velocity, tick, tick + step * 0.5, pass });
    };
    for (Roll& r : m_rolls) {
        if (running) {
            for (int i = 0; i < m_partCount; ++i) {
                const NoteChain::Part& part = m_parts[size_t(i)];
                const int pass = m_loops - (m_partCount - 1 - i);
                const double to = part.tick + part.frames * part.ticksPerSample, last = std::floor(part.tick / step) * step;
                // Pressed a little after the beat: it was meant for it
                if (r.fresh && part.tick > last && part.tick - last < step * 0.35) strike(r, part.at, last, pass);
                for (double t = std::ceil(part.tick / step) * step; t < to; t += step)
                    strike(r, std::clamp(part.at + int((t - part.tick) / part.ticksPerSample), 0, n - 1), t, pass);
            }
        } else {
            if (r.fresh) r.next = 0;
            while (r.next < n) strike(r, std::max(0, int(r.next)), -1, 0);
        }
        release(r, n);
        if (r.end >= 0) r.end -= n;
        r.next -= n;
    }
}

std::vector<Note> AudioEngine::capturedNotes(int trackId) const {
    constexpr double kSilence = 4.0; // seconds between two takes
    std::vector<LoggedNote> take;
    {
        std::lock_guard g(m_liveMutex);
        double next = -1;
        for (auto it = m_log.rbegin(); it != m_log.rend(); ++it) {
            if (it->track != trackId) continue;
            const double end = it->end < 0 ? it->start + 0.25 : it->end;
            if (next >= 0 && next - end > kSilence) break;
            take.push_back({ it->track, it->key, it->vel, it->start, end });
            next = it->start;
        }
    }
    std::vector<Note> out;
    if (take.empty()) return out;
    double bpm;
    { auto g = m_project.lock(); bpm = m_project.tempoAt(m_position.load()); }
    const double ticksPerSecond = bpm / 60.0 * PPQ, first = take.back().start;
    for (auto it = take.rbegin(); it != take.rend(); ++it) {
        Note n;
        n.start = int(std::lround((it->start - first) * ticksPerSecond));
        n.length = std::max(6, int(std::lround((it->end - it->start) * ticksPerSecond)));
        n.key = it->key;
        n.velocity = std::clamp(it->vel, 0.05f, 1.f);
        out.push_back(n);
    }
    return out;
}

void AudioEngine::allLiveNotesOff() {
    auto g = m_project.lock();
    if (!m_playing) allNotesOff();
}

void AudioEngine::previewSample(const QString& path, double ratio, float semitones, bool inTime) {
    stopPreview();
    if (std::abs(ratio - 1.0) < 1e-4 && std::abs(semitones) < 1e-3) { startPreview(SampleCache::instance().get(path), inTime); return; }
    const unsigned asked = m_previewAsked;
    m_previewJobs.setMaxThreadCount(1);
    m_previewJobs.clear();      // the sounds that were passed over
    m_previewJobs.start([=, this] {
        if (asked != m_previewAsked) return;
        const SamplePtr s = SampleCache::instance().stretched(path, ratio, semitones);
        QMetaObject::invokeMethod(this, [=, this] { if (asked == m_previewAsked) startPreview(s, inTime); }, Qt::QueuedConnection);
    });
}

void AudioEngine::startPreview(const SamplePtr& s, bool inTime) {
    std::unique_ptr<InstrumentPreview> old;
    SamplePtr last = s;
    {
        auto g = m_project.lock();
        old = std::move(m_instrumentPreview);
        std::swap(m_preview, last);
        m_previewPos = m_previewDone = 0;
        m_previewLeft = s ? s->frames() : 0;
        m_previewInTime = inTime;
        m_previewing = m_previewLeft > 0;
    }
    last.reset();
    SampleCache::instance().trim();
}

void AudioEngine::stopPreview() {
    ++m_previewAsked;       // one that is being prepared does not start
    std::unique_ptr<InstrumentPreview> old; // destroyed after the lock is released
    auto g = m_project.lock();
    m_previewLeft = 0;
    m_previewing = false;
    old = std::move(m_instrumentPreview);
    g.unlock();
}

void AudioEngine::previewInstrument(InstrumentType type, const std::vector<float>& params, int key) {
    auto next = std::make_unique<InstrumentPreview>();
    QString err;
    next->plugin = PluginHost::load(PluginManager::instance().nativeBundle(nativeProvides(type)), true, m_sr, MAX_BLOCK, &err);
    if (!next->plugin) { m_lastError = err; return; }
    next->keys[0] = key;
    warmUp(*next->plugin, params, instrumentParams(type));
    auto g = m_project.lock();
    ++m_previewAsked;
    m_previewLeft = 0;
    m_previewing = false;
    std::swap(m_instrumentPreview, next);
    g.unlock(); // the previous one is destroyed here, outside the lock
}

void AudioEngine::previewBank(const QString& path) {
    stopPreview();
    const unsigned asked = m_previewAsked;
    m_previewJobs.setMaxThreadCount(1);
    m_previewJobs.clear();
    m_previewJobs.start([=, this] {
        if (asked != m_previewAsked) return;
        const soundbank::PresetPtr sounds = soundbank::load(path, 0);
        if (!sounds || sounds->zones.empty()) return;
        QMetaObject::invokeMethod(this, [=, this] {
            if (asked != m_previewAsked) return;
            auto next = std::make_unique<InstrumentPreview>();
            auto bank = std::make_unique<SoundBankInstrument>();
            bank->prepare(m_sr);
            bank->setPreset(sounds);
            next->instrument = std::move(bank);
            next->track.type = InstrumentType::SoundFont;
            next->track.params = defaultValues(instrumentParams(InstrumentType::SoundFont));
            next->keys = soundbank::keysToTry(*sounds);
            auto g = m_project.lock();
            std::swap(m_instrumentPreview, next);
            g.unlock();     // the previous one is destroyed here, outside the lock
        }, Qt::QueuedConnection);
    });
}

// A first silent block with the right settings, on the main thread: plugins that load files
// (recordings) do it now and are ready for the first note or an export
void AudioEngine::warmUp(PluginInstance& plugin, const std::vector<float>& params, const std::vector<ParamInfo>& infos) {
    std::vector<float> sent, l(SUB_BLOCK, 0.f), r(SUB_BLOCK, 0.f);
    pushParams(plugin, sent, params, infos);
    plugin.process(l.data(), r.data(), SUB_BLOCK, {}, TransportInfo { 120.0, 0.0, false, true });
}

void AudioEngine::renderInstrumentPreview(int n) {
    if (!m_instrumentPreview) return;
    auto& p = *m_instrumentPreview;
    const int count = int(std::count_if(p.keys.begin(), p.keys.end(), [](int k) { return k >= 0; }));
    const int each = int(m_sr * (count > 1 ? 0.3f : 0.9f)), end = each * count + int(m_sr * 3.1f);
    if (p.samples >= end) return; // rang out; freed with the next preview
    p.events.clear();
    for (int i = 0; i < count; ++i) {
        const int from = each * i, to = from + each;
        if (from >= p.samples && from < p.samples + n) p.events.push_back({ from - p.samples, true, p.keys[size_t(i)], 0.8f, false, i + 1 });
        if (to >= p.samples && to < p.samples + n) p.events.push_back({ to - p.samples, false, p.keys[size_t(i)], 0.f, false, i + 1 });
    }
    float l[SUB_BLOCK] = {}, r[SUB_BLOCK] = {};
    // the transport counts as running, so beat-synced movement is heard
    if (p.instrument) p.instrument->process(l, r, n, p.events, p.track);
    else p.plugin->process(l, r, n, p.events, TransportInfo { m_project.bpm, p.samples / double(m_sr) * m_project.bpm / 60.0, true });
    for (int i = 0; i < n; ++i) { m_bus[0][0][size_t(i)] += l[i] * m_previewVolume; m_bus[0][1][size_t(i)] += r[i] * m_previewVolume; }
    p.samples += n;
}

// Sends the parameters that changed since the last block to a native plugin
void AudioEngine::pushParams(PluginInstance& plugin, std::vector<float>& sent, const std::vector<float>& values,
                             const std::vector<ParamInfo>& infos) {
    const size_t count = std::min(values.size(), infos.size());
    if (sent.size() != count) sent.assign(count, std::numeric_limits<float>::quiet_NaN());
    for (size_t i = 0; i < count; ++i) {
        if (sent[i] == values[i]) continue;
        sent[i] = values[i];
        plugin.setParameter(int(i), infos[i].toNorm(values[i]));
    }
}

void AudioEngine::pushExposed(PluginInstance& plugin, std::vector<SentParam>& sent, const std::vector<PluginParam>& params) {
    for (const auto& p : params) {
        auto it = std::find_if(sent.begin(), sent.end(), [&](const SentParam& s) { return s.id == p.id; });
        if (it != sent.end() && it->value == p.value) continue;
        if (it != sent.end()) it->value = p.value; else sent.push_back({ p.id, p.value });
        plugin.setParameter(int(p.id), p.info().toNorm(p.value));
    }
}

void AudioEngine::pollPlugins() {
    struct Told { QString param; bool known, done; };
    std::vector<Told> told;
    bool latency = false;
    const auto poll = [&](PluginInstance* plugin, bool native, std::vector<SentParam>& sent, const auto& place) {
        if (!plugin) return;
        const auto fb = plugin->takeFeedback();
        if (native || (fb.edits.empty() && !fb.valuesChanged && !fb.latencyChanged)) return;
        auto g = m_project.lock();
        const QString prefix = place();
        auto* params = m_project.pluginParams(prefix);
        if (!params) return;
        // The plugin already has these values: they are not sent back to it
        const auto take = [&](PluginParam& p, float value) {
            p.value = value;
            for (auto& s : sent) if (s.id == p.id) { s.value = value; return; }
            sent.push_back({ p.id, value });
        };
        if (fb.valuesChanged)
            for (auto& p : *params) {
                const QString id = prefix + QString::number(p.id);
                const bool moving = std::any_of(m_project.automated.begin(), m_project.automated.end(), [&](const auto& a) { return a.param == id; });
                if (!moving) take(p, plugin->parameterValue(p));
            }
        for (const auto& e : fb.edits) {
            bool known = false;
            for (auto& p : *params) if (p.id == e.id) { take(p, p.info().toValue(float(e.value))); known = true; }
            told.push_back({ prefix + QString::number(e.id), known, e.done });
        }
        if (fb.valuesChanged && fb.edits.empty()) told.push_back({ prefix, false, true });
        if (fb.latencyChanged) { plugin->reset(); latency = true; }
    };
    for (auto& [id, rt] : m_instruments) poll(rt->plugin.get(), rt->native, rt->sentExposed, [track = id] { return QStringLiteral("tr/%1/v/").arg(track); });
    for (auto& [uid, rt] : m_effects)
        poll(rt->plugin.get(), rt->native, rt->sentExposed, [this, effect = uid] {
            const auto has = [effect](const Track& t) { return std::any_of(t.effects.begin(), t.effects.end(), [effect](const EffectSlot& e) { return e.uid == effect; }); };
            int track = has(m_project.master) ? MASTER_ID : -1;
            for (const auto& t : m_project.tracks) if (has(t)) track = t.id;
            return QStringLiteral("fx/%1/%2/v/").arg(track).arg(effect);
        });
    if (latency) syncRuntime();
    for (const auto& t : told) emit pluginEdited(t.param, t.known, t.done);
}

PluginInstance* AudioEngine::pluginOf(const QString& id) {
    const QStringList at = id.split(QLatin1Char('/'));
    if (at.size() < 3) return nullptr;
    return at[0] == QLatin1String("tr") ? trackPlugin(at[1].toInt()) : at[0] == QLatin1String("fx") ? effectPlugin(at[2].toInt()) : nullptr;
}

// ---------------------------------------------------------------------------
// Sync runtime objects with the project (main thread)
// ---------------------------------------------------------------------------
void AudioEngine::syncRuntime() {
    // Another sample rate: instruments and effects were made for the previous one, and would play out of tune
    if (m_runtimeRate != m_sr) {
        m_runtimeRate = m_sr;
        storePluginStates();
        decltype(m_instruments) instruments;    // freed after the lock
        decltype(m_effects) effects;
        auto g = m_project.lock();
        instruments.swap(m_instruments);
        effects.swap(m_effects);
        m_frozen.clear();
        m_sounding.clear();
    }

    // 1) Work outside the lock: load samples, stretch clips, load plugins
    struct Load { int id; QString path; SamplePtr s; int pad = -1; };
    std::vector<Load> loads;
    struct Bank { int id; QString path; int preset; soundbank::PresetPtr sounds; QString error; };   // also what is given back, freed after the lock
    std::vector<Bank> banks;
    struct ClipPrep { int id; QString path; double ratio; float pitch; SamplePtr s; std::vector<SampleCache::Place> by; std::vector<VoiceNote> voice; };
    std::vector<ClipPrep> clipPreps;
    struct PlugReq {
        bool instrument; int id; QString path; QByteArray state; bool native; std::unique_ptr<PluginInstance> inst;
        std::vector<float> params;                    // native plugins
        const std::vector<ParamInfo>* infos = nullptr;
        QString file;                                 // the sound it is given
    };
    std::vector<PlugReq> plugReqs;
    struct Given { bool instrument; int id; QString file; };
    std::vector<Given> given;                         // to plugins that are already there
    auto& plugins = PluginManager::instance();
    auto needsEffect = [&](const EffectSlot& e) {
        QString path = e.type == EffectType::Vst3 ? e.pluginPath : plugins.nativeBundle(nativeProvides(e.type));
        if (path.isEmpty()) {
            if (e.type != EffectType::Vst3)
                m_lastError = QStringLiteral("The %1 plugin is missing or disabled (Tools › Plugins).").arg(effectName(e.type));
            return;
        }
        auto it = m_effects.find(e.uid);
        if (it == m_effects.end() || it->second->type != e.type || it->second->pluginPath != path || !it->second->plugin)
            plugReqs.push_back({ false, e.uid, path, e.type == EffectType::Vst3 ? e.pluginState : QByteArray(), e.type != EffectType::Vst3, nullptr,
                                 e.params, &effectParams(e.type), e.file });
        else if (it->second->file != e.file) given.push_back({ false, e.uid, e.file });
    };
    struct Frozen { int id; QString path; SamplePtr s; };
    std::vector<Frozen> frozen;
    {
        auto g = m_project.lock();
        for (auto& t : m_project.tracks) {
            if (!t.frozen.isEmpty()) { frozen.push_back({ t.id, t.frozen, nullptr }); continue; }   // plays its recording
            for (auto& e : t.effects) needsEffect(e);
            if (!t.isInstrument()) continue;
            auto it = m_instruments.find(t.id);
            const bool fresh = it == m_instruments.end() || it->second->type != t.type;
            if (t.type == InstrumentType::Sampler) {
                if (fresh || it->second->samplePath != t.samplePath) loads.push_back({ t.id, t.samplePath, nullptr });
            } else if (t.type == InstrumentType::DrumPads) {
                for (int i = 0; i < pads::COUNT * pads::MOST; ++i) {
                    const QString path = pads::path(t, i / pads::MOST, i % pads::MOST);
                    if (fresh ? !path.isEmpty() : path != (i < int(it->second->padSamples.size()) ? it->second->padSamples[size_t(i)] : QString())) loads.push_back({ t.id, path, nullptr, i });
                }
            } else if (t.type == InstrumentType::SoundFont) {
                if (fresh || it->second->samplePath != t.samplePath || it->second->bankPreset != t.bankPreset) banks.push_back({ t.id, t.samplePath, t.bankPreset, nullptr, {} });
            } else if (t.type == InstrumentType::Vst3) {
                if (!t.pluginPath.isEmpty() && (fresh || it->second->pluginPath != t.pluginPath || !it->second->plugin))
                    plugReqs.push_back({ true, t.id, t.pluginPath, t.pluginState, false, nullptr });
            } else {
                const QString path = plugins.nativeBundle(nativeProvides(t.type));
                if (path.isEmpty())
                    m_lastError = QStringLiteral("The %1 plugin is missing or disabled (Tools › Plugins).").arg(instrumentName(t.type));
                else if (fresh || it->second->pluginPath != path || !it->second->plugin)
                    plugReqs.push_back({ true, t.id, path, {}, true, nullptr, t.params, &instrumentParams(t.type), t.samplePath });
                else if (it->second->samplePath != t.samplePath) given.push_back({ true, t.id, t.samplePath });
            }
        }
        for (auto& e : m_project.master.effects) needsEffect(e);
        const TempoMap map = m_project.tempoMap();
        for (auto& c : m_project.clips) {
            if (c.type != ClipType::Audio) continue;
            double ratio = 1.0;
            std::vector<SampleCache::Place> by;
            if (c.tempoSync && c.sourceBpm > 1) {
                const double from = c.start - c.offset, to = c.start + c.length;     // from the first tick of the sound
                ratio = c.sourceBpm / map.bpmAt(from);
                if (!map.steady(from, to) || !c.warp.empty()) {
                    // (a little further than the clip: what is longer goes on at the same pace)
                    std::set<double> ticks { from, std::max(to, from + 1), std::max(to, from + 1) + PPQ };
                    for (const WarpPoint& p : c.warp) if (p.tick < to - from) ticks.insert(from + p.tick);
                    for (size_t i = 0; i < m_project.tempos.size(); ++i) {
                        const TempoPoint& t = m_project.tempos[i];
                        const double end = t.glide && i + 1 < m_project.tempos.size() ? m_project.tempos[i + 1].tick : t.tick;
                        for (double at = t.tick; at <= end; at += PPQ / 4) if (at > from && at < to) ticks.insert(at);
                    }
                    for (const double at : ticks) by.push_back({ map.secondsBetween(from, at), warp::secondsAt(c, at - from) });
                    // Already in time (a track that was recorded while the tempo changed): it stays untouched
                    if (std::all_of(by.begin(), by.end(), [](const auto& x) { return std::abs(x.out - x.in) < 0.0005; })) { by.clear(); ratio = 1; }
                }
            }
            clipPreps.push_back({ c.id, c.audioPath, ratio, c.pitch, nullptr, std::move(by), c.voice });
        }
    }
    {
        std::vector<SampleCache::Request> wanted;
        for (const auto& f : frozen) wanted.push_back({ f.path });
        for (const auto& l : loads) wanted.push_back({ l.path });
        for (const auto& c : clipPreps) wanted.push_back({ c.path, c.ratio, c.pitch, &c.by, &c.voice });
        SampleCache::instance().prepare(wanted);
    }
    for (auto& f : frozen) f.s = SampleCache::instance().get(f.path);
    for (auto& l : loads) l.s = SampleCache::instance().get(l.path);
    for (auto& b : banks) if (!b.path.isEmpty()) b.sounds = soundbank::load(b.path, b.preset, &b.error);
    for (auto& c : clipPreps) c.s = c.by.empty() ? SampleCache::instance().stretched(c.path, c.ratio, c.pitch, &c.voice) : SampleCache::instance().warped(c.path, c.by, c.pitch, &c.voice);
    QStringList held;
    for (auto& r : plugReqs) {
        QString err;
        if (!r.native && guard::isHeld(r.path)) {
            const QString name = QFileInfo(r.path).completeBaseName();
            m_lastError = QStringLiteral("Halfstar Studio stopped the last time that %1 was opened.").arg(name);
            if (!held.contains(name)) held << name;
            continue;
        }
        const auto opening = r.native ? nullptr : std::make_unique<guard::Opening>(r.path);
        r.inst = PluginHost::load(r.path, r.instrument, m_sr, MAX_BLOCK, &err);
        if (r.inst && !r.state.isEmpty()) r.inst->loadState(r.state);
        if (!r.inst) m_lastError = err;
        if (r.inst && !r.file.isEmpty()) if (const auto s = SampleCache::instance().get(r.file)) r.inst->setSound(s->left.data(), s->right.data(), s->frames(), s->sampleRate);
        if (r.inst && r.native && r.infos) warmUp(*r.inst, r.params, *r.infos);
    }

    // Not from here: the answer can change the project
    if (!held.isEmpty()) QMetaObject::invokeMethod(this, [this, held] { emit pluginsHeld(held); }, Qt::QueuedConnection);

    // The plugin copies the sound, and goes on playing meanwhile
    for (const auto& [instrument, id, file] : given) {
        const auto s = SampleCache::instance().get(file);
        PluginInstance& plugin = instrument ? *m_instruments.at(id)->plugin : *m_effects.at(id)->plugin;
        if (s) plugin.setSound(s->left.data(), s->right.data(), s->frames(), s->sampleRate); else plugin.setSound(nullptr, nullptr, 0, m_sr);
        (instrument ? m_instruments.at(id)->samplePath : m_effects.at(id)->file) = file;
    }

    // Plugins that work on what comes next need the last samples of the others: with room for new tracks
    bool late = !m_history.empty();
    std::map<int, History> taps, waiting;
    const auto listens = [](const Track& t) { return t.frozen.isEmpty() && std::any_of(t.effects.begin(), t.effects.end(), [](const EffectSlot& e) { return sidechainParam(e.type) >= 0; }); };
    {
        auto g = m_project.lock();
        for (const Track& t : m_project.tracks) {
            late |= t.delay != 0.f;
            if (!m_taps.count(t.id) && std::any_of(t.sends.begin(), t.sends.end(), [](const Send& s) { return s.pre; })) taps[t.id];
            if (!m_waiting.count(t.id) && listens(t)) waiting[t.id];
            late |= listens(t);     // it may have to wait for a track that is mixed after it
        }
    }
    for (auto& [id, tap] : taps) for (auto& side : tap) side.assign(HISTORY, 0.f);
    const auto delays = [](const std::unique_ptr<PluginInstance>& p) { return p && p->latency() > 0; };
    for (const auto& r : plugReqs) late |= delays(r.inst);
    for (const auto& [id, rt] : m_instruments) late |= delays(rt->plugin);
    for (const auto& [uid, rt] : m_effects) late |= delays(rt->plugin);
    decltype(m_history) more;
    if (late) for (size_t have = m_history.size(), want = std::min<size_t>(m_project.tracks.size() + 9, MAX_TRACKS); have + more.size() < want;)
        for (auto& side : more.emplace_back()) side.assign(HISTORY, 0.f);

    if (!late) waiting.clear();
    for (auto& [id, sound] : waiting) for (auto& side : sound) side.assign(HISTORY, 0.f);

    // 2) Swap under the lock. What is replaced is freed after it: a plugin can take its time to leave
    std::vector<std::unique_ptr<InstrumentRT>> goneInstruments;
    std::vector<std::unique_ptr<EffectRT>> goneEffects;
    std::vector<std::unique_ptr<PluginInstance>> gonePlugins;
    auto g = m_project.lock();
    std::map<int, bool> seen;
    for (auto& t : m_project.tracks) {
        if (!t.isInstrument() || !t.frozen.isEmpty()) continue;
        seen[t.id] = true;
        auto& slot = m_instruments[t.id];
        if (!slot || slot->type != t.type) {
            goneInstruments.push_back(std::move(slot));
            slot = std::make_unique<InstrumentRT>();
            slot->type = t.type;
            slot->inst = createInstrument(t.type);
            if (slot->inst) slot->inst->prepare(m_sr);
            slot->bufL.assign(SUB_BLOCK, 0.f);
            slot->bufR.assign(SUB_BLOCK, 0.f);
        }
    }
    for (const auto& t : m_project.tracks) if (const auto it = m_instruments.find(t.id); it != m_instruments.end()) {
        InstrumentRT& rt = *it->second;
        rt.notes.sync(t.noteEffects);
        rt.drums = pads::is(t) || !arranging::drumRole(t).isEmpty();
        if (rt.notesFrom == t.notesFrom) continue;
        // The ends of the notes it plays for the other track will not come
        rt.notesFrom = t.notesFrom;
        rt.notes.reset();
        if (rt.inst) rt.inst->allNotesOff();
        if (rt.plugin) rt.plugin->allNotesOff();
    }
    for (auto it = m_instruments.begin(); it != m_instruments.end();) {
        if (seen.count(it->first)) { ++it; continue; }
        goneInstruments.push_back(std::move(it->second));
        it = m_instruments.erase(it);
    }
    for (auto& l : loads) {
        auto it = m_instruments.find(l.id);
        if (it == m_instruments.end()) continue;
        if (l.pad >= 0) {
            it->second->padSamples.resize(pads::COUNT * pads::MOST);
            it->second->padSamples[size_t(l.pad)] = l.path;
            if (auto* d = dynamic_cast<DrumPadsInstrument*>(it->second->inst.get())) d->setSound(l.pad / pads::MOST, l.pad % pads::MOST, l.s);
            continue;
        }
        it->second->samplePath = l.path;
        if (auto* s = dynamic_cast<SamplerInstrument*>(it->second->inst.get())) s->setSample(l.s);
    }

    for (auto& b : banks) {
        auto it = m_instruments.find(b.id);
        if (it == m_instruments.end()) continue;
        it->second->samplePath = b.path;
        it->second->bankPreset = b.preset;
        it->second->bankError = b.error;
        if (auto* s = dynamic_cast<SoundBankInstrument*>(it->second->inst.get())) b.sounds = s->setPreset(std::move(b.sounds));
    }

    std::map<int, EffectType> fxSeen;
    for (auto& t : m_project.tracks) if (t.frozen.isEmpty()) for (auto& e : t.effects) fxSeen[e.uid] = e.type;
    for (auto& e : m_project.master.effects) fxSeen[e.uid] = e.type;
    for (auto it = m_effects.begin(); it != m_effects.end();) {
        if (fxSeen.count(it->first) && fxSeen[it->first] == it->second->type) { ++it; continue; }
        goneEffects.push_back(std::move(it->second));
        it = m_effects.erase(it);
    }

    for (auto& r : plugReqs) {
        if (r.instrument) {
            auto it = m_instruments.find(r.id);
            if (it == m_instruments.end()) continue;
            gonePlugins.push_back(std::exchange(it->second->plugin, std::move(r.inst)));
            it->second->pluginPath = r.path;
            it->second->samplePath = r.file;
            it->second->native = r.native;
            it->second->sent.clear();
            it->second->sentExposed.clear();
            it->second->sentBend = it->second->sentModulation = it->second->sentPressure = 0.f;
        } else {
            if (!fxSeen.count(r.id)) continue;
            auto& slot = m_effects[r.id];
            if (!slot) { slot = std::make_unique<EffectRT>(); }
            slot->type = fxSeen[r.id];
            gonePlugins.push_back(std::exchange(slot->plugin, std::move(r.inst)));
            slot->pluginPath = r.path;
            slot->native = r.native;
            slot->file = r.file;
            slot->sidechain = r.native ? sidechainParam(slot->type) : -1;
            slot->sent.clear();
            slot->sentExposed.clear();
        }
    }
    // Which of the other outputs of an instrument are on a track
    for (auto& [id, rt] : m_instruments) {
        if (!rt->plugin || rt->native) continue;
        std::vector<int> pairs;
        for (const auto& t : m_project.tracks) if (t.outputOf == id) pairs.push_back(t.outputPair);
        std::sort(pairs.begin(), pairs.end());
        pairs.erase(std::unique(pairs.begin(), pairs.end()), pairs.end());
        rt->plugin->useOutputs(pairs);
    }

    std::map<int, FrozenRT> nowFrozen;
    for (auto& f : frozen) {
        auto& rt = nowFrozen[f.id];
        if (const auto it = m_frozen.find(f.id); it != m_frozen.end() && it->second.path == f.path) rt = it->second;
        rt.sample = f.s;
        rt.path = f.path;
    }
    m_frozen = std::move(nowFrozen);

    for (auto& [id, rt] : m_instruments) rt->latency = rt->plugin ? rt->plugin->latency() : 0;
    for (auto& [uid, rt] : m_effects) {
        const int late = rt->plugin ? rt->plugin->latency() : 0;
        if (late != rt->latency) rt->part.prepare(late);
        rt->latency = late;
    }
    if (m_loudnessRate != m_sr) { m_loudness.prepare(m_sr); m_loudnessRate = m_sr; }
    for (auto& h : more) m_history.push_back(std::move(h));
    m_waiting.merge(waiting);
    for (auto it = m_waiting.begin(); it != m_waiting.end();) {
        if (const Track* t = m_project.track(it->first); t && listens(*t)) ++it;
        else { waiting[it->first] = std::move(it->second); it = m_waiting.erase(it); }
    }
    m_ears.reserve(size_t(MAX_TRACKS));
    m_taps.merge(taps);
    for (auto it = m_taps.begin(); it != m_taps.end();) {
        const Track* t = m_project.track(it->first);
        if (t && std::any_of(t->sends.begin(), t->sends.end(), [](const Send& s) { return s.pre; })) ++it;
        else { taps[it->first] = std::move(it->second); it = m_taps.erase(it); }        // freed after the lock
    }
    followTracks();

    std::map<int, SamplePtr> clips;
    for (auto& c : clipPreps) if (c.s) clips[c.id] = c.s;
    m_audioClips.swap(clips);               // the sounds that nobody plays any more are freed after the lock too
    m_syncedVersion = m_project.structureVersion;
    g.unlock();
    clips.clear();
    // Every tempo tried left a copy of the loops
    SampleCache::instance().trim(size_t(1) << 30);
}

PluginInstance* AudioEngine::trackPlugin(int trackId) {
    auto it = m_instruments.find(trackId);
    return it != m_instruments.end() ? it->second->plugin.get() : nullptr;
}

PluginInstance* AudioEngine::effectPlugin(int uid) {
    auto it = m_effects.find(uid);
    return it != m_effects.end() ? it->second->plugin.get() : nullptr;
}

void AudioEngine::retryPlugins() {
    {
        auto g = m_project.lock();
        for (auto& [id, rt] : m_instruments) if (!rt->plugin) rt->pluginPath.clear();
        for (auto& [uid, rt] : m_effects) if (!rt->plugin) rt->pluginPath.clear();
    }
    syncRuntime();
}

void AudioEngine::storePluginStates() {
    pollPlugins();      // the last moves
    auto g = m_project.lock();
    for (auto& t : m_project.tracks) {
        if (t.isInstrument() && t.type == InstrumentType::Vst3)
            if (auto* p = trackPlugin(t.id)) t.pluginState = p->saveState();
        for (auto& e : t.effects)
            if (e.type == EffectType::Vst3) if (auto* p = effectPlugin(e.uid)) e.pluginState = p->saveState();
    }
    for (auto& e : m_project.master.effects)
        if (e.type == EffectType::Vst3) if (auto* p = effectPlugin(e.uid)) e.pluginState = p->saveState();
}

void AudioEngine::restoreEffectStates(const std::map<int, QByteArray>& states) {
    for (const auto& [uid, state] : states) if (auto* p = state.isEmpty() ? nullptr : effectPlugin(uid); p && p->saveState() != state) p->loadState(state);
}

std::vector<AudioEngine::PluginState> AudioEngine::leavingPlugins() {
    std::vector<PluginState> out;
    auto g = m_project.lock();
    std::map<int, QString> kept;
    const auto effects = [&](const Track& t) { for (const auto& e : t.effects) if (e.type == EffectType::Vst3) kept[e.uid] = e.pluginPath; };
    for (const auto& t : m_project.tracks) {
        if (!t.frozen.isEmpty()) continue;
        if (t.isInstrument() && t.type == InstrumentType::Vst3) kept[t.id] = t.pluginPath;
        effects(t);
    }
    effects(m_project.master);
    const auto look = [&](int id, bool native, PluginInstance* plugin, const QString& path) {
        if (native || !plugin) return;
        if (const auto it = kept.find(id); it == kept.end() || it->second != path) out.push_back({ id, path, plugin->saveState() });
    };
    for (const auto& [id, rt] : m_instruments) look(id, rt->native, rt->plugin.get(), rt->pluginPath);
    for (const auto& [uid, rt] : m_effects) look(uid, rt->native, rt->plugin.get(), rt->pluginPath);
    return out;
}

QString AudioEngine::bankError(int trackId) const {
    const auto it = m_instruments.find(trackId);
    return it != m_instruments.end() ? it->second->bankError : QString();
}

int AudioEngine::slotOf(int trackId) const {
    if (trackId == MASTER_ID) return 0;
    const int i = m_project.trackIndex(trackId);
    return i < 0 || i + 1 >= MAX_TRACKS ? -1 : i + 1;
}

float AudioEngine::trackPeak(int trackId, int side) const {
    auto g = m_project.lock();
    const int s = slotOf(trackId);
    return s < 0 ? 0.f : m_peaks[size_t(s)][size_t(side & 1)].load();
}

void AudioEngine::writeScope(int trackId, const float* L, const float* R, int n) {
    for (Scope& scope : m_scopes) {
        if (scope.track() != trackId) continue;
        // Where the song was when this sound was asked for: plugins give it back a little later
        const int slot = std::max(0, slotOf(trackId)), late = m_routing.departure(slot);
        scope.write(L, R, n, [&](int i) {
            if (!m_playing || m_countIn.load() > 0) return -1.f;
            const NoteChain::Part& part = m_parts[m_partCount > 1 && i >= m_parts[1].at ? 1 : 0];
            return float(std::max(0.0, part.tick + (i - part.at - late) * part.ticksPerSample));
        });
    }
}
void AudioEngine::readScope(float* out, int n) const {
    const unsigned head = m_scopes[0].head();
    for (int i = 0; i < n; ++i) {
        const auto p = m_scopes[0].at(head - unsigned(n) + unsigned(i));
        out[i] = (p.left + p.right) * 0.5f;
    }
}

float AudioEngine::effectReduction(int uid) const {
    auto it = m_effects.find(uid);
    return it != m_effects.end() ? it->second->reduction.load() : 0.f;
}

double AudioEngine::Compared::Ear::hear(const float* L, const float* R, int n) {
    double sum = 0;
    for (int i = 0; i < n; ++i) {
        const float l = bright.process(cut.process(L[i], 0), 0), r = bright.process(cut.process(R[i], 1), 1);
        sum += double(l) * l + double(r) * r;
    }
    return sum / std::max(1, n);
}
void AudioEngine::Compared::enter(const float* L, const float* R, int n, float sr, int now) {
    if (turn != now) {
        turn = now;
        heard = 0;
        gain = 1000.f;
        for (Ear* e : { &before, &after }) {
            e->power = 0;
            e->cut.reset();
            e->bright.reset();
            e->cut.set(dsp::Biquad::HighPass, sr, 60, 0.5f);
            e->bright.set(dsp::Biquad::HighShelf, sr, 1700, 0.7071f, 4);
        }
    }
    passing = before.hear(L, R, n);
}
void AudioEngine::Compared::leave(const float* L, const float* R, int n, float sr) {
    const double out = after.hear(L, R, n);
    if (passing < 1e-6) return;         // a silence says nothing
    const double part = std::max(double(n) / double(heard + n), double(n) / (4.0 * double(sr)));
    heard += n;
    before.power += (passing - before.power) * part;
    after.power += (out - after.power) * part;
    if (heard > int64_t(sr) && after.power > 1e-10) gain = float(10 * std::log10(after.power / before.power));
}

void AudioEngine::measureLoudness(int trackId) {
    if (m_measured.exchange(trackId) != trackId) ++m_measureTurn;
}
bool AudioEngine::effectLoudness(int uid, float* db) const {
    const auto it = m_effects.find(uid);
    const float g = it != m_effects.end() ? it->second->loudness.gain.load() : 1000.f;
    if (g < 999) *db = g;
    return g < 999;
}
bool AudioEngine::chainLoudness(float* db) const {
    const float g = m_chain.gain;
    if (g < 999) *db = g;
    return g < 999;
}
void AudioEngine::playBare(int trackId, float gainDb) {
    m_bareGain = dsp::dbToGain(std::clamp(gainDb, -36.f, 36.f));
    m_bare = trackId;
}

// ---------------------------------------------------------------------------
// Rendering
// ---------------------------------------------------------------------------
void AudioEngine::captureCallback(const float* in, int frames) {
    const int channels = m_inputChannels;
    if (!in || channels <= 0) return;
    const bool recording = m_recording;
    float pk = 0;
    std::lock_guard r(m_recMutex);
    for (auto& t : m_takings) {
        if (t->source) continue;
        int left = t->input > 0 ? t->input - 1 : t->input < 0 ? -t->input - 1 : 0;
        int right = t->input > 0 ? left : left + 1;
        if (left >= channels) left = right = -1;                    // another sound card had it
        else if (right >= channels) right = left;
        if (left >= 0) for (int i = 0; i < frames; ++i) pk = std::max({ pk, std::abs(in[i * channels + left]), std::abs(in[i * channels + right]) });
        t->live.push(in, frames, channels, left, right);
        if (!recording) continue;
        for (int i = 0; i < frames; ++i) {
            const float l = left < 0 ? 0.f : in[i * channels + left], r = left < 0 ? 0.f : in[i * channels + right];
            t->l.write(&l, 1);
            t->r.write(&r, 1);
            t->peaks.write(&l, &r, 1, m_position, m_sr);
        }
    }
    m_inputPeak = std::max(pk, m_inputPeak.load() * 0.9f);
}

void AudioEngine::audioCallback(float* out, int frames) {
    std::memset(out, 0, sizeof(float) * size_t(frames) * 2);
    if (m_offline) return;
    auto g = m_project.lockForSound();
    if (m_offline) return;      // an export began while we waited: this block would be missing from the file
    if (!m_syncedVersion) return;           // nothing is loaded yet
    const auto started = std::chrono::steady_clock::now();
    m_machines.tell(std::chrono::duration<double>(started.time_since_epoch()).count(), m_soundAt);
    const double from = m_position;
    int done = 0;
    while (done < frames) {
        const int n = std::min(frames - done, MAX_BLOCK);
        m_ahead = done / double(m_sr);
        setClock();
        renderBlock(m_tmpL.data(), m_tmpR.data(), n, true);
        for (int i = 0; i < n; ++i) {
            out[(done + i) * 2] = m_tmpL[size_t(i)];
            out[(done + i) * 2 + 1] = m_tmpR[size_t(i)];
        }
        done += n;
    }
    m_blockCount.fetch_add(1, std::memory_order_acq_rel);
    m_blockAt = std::chrono::duration<double>(started.time_since_epoch()).count();
    m_blockTick = from;
    m_blockLong = frames / m_sr;
    if (const double gone = m_position - from; gone > 0) m_blockRate = gone * m_sr / frames;        // it went around: as before
    m_blockCount.fetch_add(1, std::memory_order_acq_rel);
    const double used = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
    const float load = float(used * m_sr / std::max(1, frames));
    m_cpuLoad = m_cpuLoad.load() + (load - m_cpuLoad.load()) * 0.08f;
}

double AudioEngine::shownTicks() {
    const double at = m_position;
    if (!m_playing || m_offline) { m_glide = -1; return at; }
    double began = 0, tick = 0, rate = 0, length = 0;
    for (int tries = 0; tries < 4; ++tries) {
        const unsigned count = m_blockCount.load(std::memory_order_acquire);
        began = m_blockAt; tick = m_blockTick; rate = m_blockRate; length = m_blockLong;
        if (!(count & 1) && count == m_blockCount.load(std::memory_order_acquire)) break;
    }
    const double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    if (rate <= 0) return at;
    // Blocks do not come exactly on time: the head goes on at its own pace, and is only led to theirs
    double where = tick + rate * std::clamp(now - began, 0.0, length * 2);
    if (const int start = m_project.loopStart, end = m_project.loopEnd; m_project.looping && !m_liveOn && end > start && tick < end && where >= end) where = start + std::fmod(where - end, double(end - start));
    if (m_glide >= 0) {
        const double passed = std::clamp(now - m_glideAt, 0.0, 0.25), guess = m_glide + rate * passed, away = where - guess;
        if (std::abs(away) < rate * 0.1) where = guess + away * (1 - std::exp(-passed / 0.12));
    }
    m_glide = where;
    m_glideAt = now;
    return where;
}

void AudioEngine::setClock() {
    const double tick = m_position.load(), perSecond = tempo().bpmAt(tick) * PPQ / 60.0;
    const bool loop = m_project.looping && !m_liveOn && !m_punching;
    double late = m_routing.departure(0) / double(m_sr);
    if (m_device && m_device->playback.internalSampleRate > 0) late += double(m_device->playback.internalPeriodSizeInFrames) * m_device->playback.internalPeriods / m_device->playback.internalSampleRate;
    std::lock_guard g(m_liveMutex);
    if (!m_playing) return;
    m_clock.wall = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count() + m_ahead;
    m_clock.tick = tick;
    m_clock.perSecond = perSecond;
    m_clock.before = m_countIn.load() / double(m_sr) * perSecond;
    m_clock.loopStart = m_project.loopStart;
    m_clock.loopLength = loop ? std::max(m_project.meter.barTicks(), m_project.loopEnd - m_project.loopStart) : 0;
    m_clock.late = late;
    m_clock.loops = m_loops;
}

void AudioEngine::renderBlock(float* outL, float* outR, int n, bool realtime) {
    const NoDenormals fast;
    m_outL = outL; m_outR = outR; m_outPos = 0;
    int done = 0;
    while (done < n) {
        const int m = untilTempoChange(std::min(SUB_BLOCK, n - done));
        m_busy = 0;
        renderSub(m, realtime);
        // Waking the other cores has a price: they come when the tracks take a tenth of the time there is
        const float busy = float(m_busy.load()) * 1e-9f * m_sr / float(m);
        m_heavy += (busy - m_heavy) * 0.1f;
        m_sharing = m_offline || m_alwaysShare || m_heavy > (m_sharing ? 0.07f : 0.1f);
        done += m;
        m_outPos += m;
    }
}

// Built again when the tempo was changed. The project is locked
const TempoMap& AudioEngine::tempo() {
    if (m_liveOn && m_position >= m_liveFrom) return m_liveMap;
    if (m_tempoBpm != m_project.bpm || m_tempoPoints != m_project.tempos) {
        m_tempoBpm = m_project.bpm;
        m_tempoPoints = m_project.tempos;
        m_tempo = m_project.tempoMap();
    }
    return m_tempo;
}

// A block ends where the tempo changes: notes near it are as exact as anywhere else, and an export
// has them at the same sample as what was heard
int AudioEngine::untilTempoChange(int n) {
    const TempoMap& map = tempo();
    if (map.constant() || !m_playing || m_countIn.load() > 0) return n;
    const double now = m_position.load();
    for (const TempoPoint& point : m_tempoPoints) {
        if (point.tick <= now) continue;
        const double samples = std::ceil(map.secondsBetween(now, point.tick) * m_sr - 0.02);
        return samples >= 1 && samples < n ? int(samples) : n;
    }
    return n;
}

template <class Job> void AudioEngine::share(int count, const Job& job) {
    const auto timed = [&](int i) {
        const auto from = std::chrono::steady_clock::now();
        job(i);
        m_busy.fetch_add(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - from).count(), std::memory_order_relaxed);
    };
    if (m_sharing) m_workers.run(count, timed);
    else for (int i = 0; i < count; ++i) timed(i);
}

// The next sample of a click, whose level and pitch are in m_metroEnv and m_metroFreq
float AudioEngine::clickSample() {
    const float level = float(m_metroEnv) * m_click.volume;
    m_metroPhase += m_metroFreq / m_sr;
    m_metroPhase -= std::floor(m_metroPhase);
    // As long at every sample rate
    const auto dies = [&](double seconds) { m_metroEnv *= std::exp(-1.0 / (seconds * m_sr)); };
    switch (m_click.sound) {
    case Click::Wood: {     // two blocks, short and hollow
        dies(0.007);
        const float turn = float(m_metroPhase);
        return level * 0.6f * (dsp::fastSine(turn) + 0.45f * dsp::fastSine(turn * 2.0f) * float(m_metroEnv));
    }
    case Click::Tick: {     // a stick on the edge of a cymbal: brighter on the first beat
        dies(0.0035);
        const float noise = m_clickNoise.next(), high = noise - m_clickBefore * float(1.6 - m_metroFreq / 2000.0);
        m_clickBefore = noise;
        return level * 0.45f * high;
    }
    default:
        dies(0.0139);
        return level * 0.5f * float(std::sin(m_metroPhase * TWO_PI));
    }
}

void AudioEngine::setClick(const Click& c) {
    auto g = m_project.lock();
    m_click = c;
    m_click.sound = std::clamp(c.sound, 0, int(Click::SoundCount) - 1);
    m_click.volume = std::clamp(c.volume, 0.f, 1.f);
    m_click.countIn = std::clamp(c.countIn, 0, 4);
}
AudioEngine::Click AudioEngine::click() const { auto g = m_project.lock(); return m_click; }
void AudioEngine::setClickFromSettings() {
    const QSettings s;
    const Click usual;
    setClick({ s.value("metronome/sound", usual.sound).toInt(), s.value("metronome/volume", usual.volume).toFloat(), s.value("metronome/halves", usual.halves).toBool(),
               s.value("metronome/onlyRecording", usual.onlyRecording).toBool(), s.value("recording/countIn", true).toBool() ? std::max(1, s.value("recording/countInBars", 1).toInt()) : 0 });
}

void AudioEngine::renderSub(int n, bool realtime) {
    const TempoMap& map = tempo();
    double tps = map.bpmAt(m_position.load()) * PPQ / (60.0 * m_sr);    // ticks per sample
    // Where the song is some samples later
    const auto later = [&](double tick, int samples) { return map.constant() ? tick + samples * tps : map.after(tick, samples / double(m_sr)); };
    const auto pace = [&](double from, double to, int samples) { return samples > 0 ? (to - from) / samples : tps; };
    for (auto& [id, rt] : m_instruments) rt->events.clear();

    if (realtime) {
        std::lock_guard g(m_liveMutex);
        for (auto& e : m_live) {
            // A key hit and released within a block: the release comes after, or the note would never end
            for (auto& [id, rt] : m_instruments) {
                if (!plays(id, *rt, e.track)) continue;
                auto& ev = rt->events;
                const bool same = !e.on && std::any_of(ev.begin(), ev.end(), [&](const NoteEvent& o) { return o.on && o.voiceTag == -1000 - e.key; });
                // Struck again at once: the end of the first one does not take the second one with it
                if (e.on) for (NoteEvent& o : ev) if (!o.on && o.voiceTag == -1000 - e.key) o.offset = 0;
                ev.push_back({ same ? n - 1 : 0, e.on, e.key, e.vel, false, -1000 - e.key, true });
            }
        }
        m_live.clear();
    }

    // Clear the mixer inputs
    const int slotCount = std::min(int(m_project.tracks.size()) + 1, MAX_TRACKS);
    followTracks();
    updateRouting(slotCount);
    for (int s = 0; s < slotCount; ++s) {
        std::fill_n(m_bus[size_t(s)][0].begin(), n, 0.f);
        std::fill_n(m_bus[size_t(s)][1].begin(), n, 0.f);
    }

    double t0 = m_position.load();
    m_partCount = 1;
    m_parts[0] = { 0, n, m_idleTick, tps, m_pass };
    m_idleTick += n * tps;
    const bool countIn = m_playing && m_countIn.load() > 0;
    const bool running = m_playing && !countIn;
    m_taping = running && m_recording && realtime;
    if (running) {
        // The loop section is at least a bar long: no runaway looping
        const bool loop = m_exporting ? m_exportingLoop : m_project.looping && !m_liveOn && !m_punching;
        const double start = double(m_project.loopStart);
        const double end = std::max(start + m_project.meter.barTicks(), double(m_project.loopEnd));
        const auto place = [&](const QString& param) { return heardAt(param, t0); };
        if (loop && (t0 >= end || t0 < start)) {
            // The last block stopped exactly at the end
            m_looped = t0 >= end && t0 < end + n * tps;
            if (m_looped) { ++m_pass; ++m_loops; if (m_recording) ++m_recordWraps; }
            endSounding(0);
            m_since = start;
            t0 = start;
        }
        const double t1 = later(t0, n);
        if (!map.constant()) tps = pace(t0, t1, n);
        if (loop && t1 > end) {
            const int split = std::clamp(int(map.constant() ? (end - t0) / tps : map.secondsBetween(t0, end) * m_sr), 0, n);
            automation::apply(m_project, t0, true, place);
            m_cutAt = end; // notes still sounding at the loop point are released there
            const double before = map.constant() ? tps : pace(t0, end, split);
            collectEvents(t0, end, split, before);
            endSounding(std::max(0, split - 1));
            m_cutAt = -1;
            std::map<int, std::vector<NoteEvent>> first;
            for (auto& [id, rt] : m_instruments) { first[id] = std::move(rt->events); rt->events.clear(); }
            ++m_pass;
            ++m_loops;
            if (m_recording) ++m_recordWraps;
            const double t1b = later(start, n - split), then = map.constant() ? tps : pace(start, t1b, n - split);
            collectEvents(start, t1b, n - split, then);
            for (auto& [id, rt] : m_instruments) {
                for (auto& e : rt->events) e.offset += split;
                auto& f = first[id];
                f.insert(f.end(), rt->events.begin(), rt->events.end());
                rt->events = std::move(f);
            }
            m_partCount = 2;
            m_parts[0] = { 0, split, t0, before, m_pass - 1 };
            m_parts[1] = { split, n - split, start, then, m_pass };
            renderAudioClips(t0, 0, split, before);
            renderAudioClips(start, split, n - split, then);
            renderFrozen(t0, 0, split, before, true);
            renderFrozen(start, split, n - split, then, true);
            m_position = t1b;
            m_since = start;
            m_looped = true;
        } else if (m_liveOn) {
            m_parts[0] = { 0, n, t0, tps, m_pass };
            const double until = m_liveFrom;
            const int split = std::clamp(int((until - t0) / tps + 0.48), 0, n);
            automation::apply(m_project, t0, t0 < until, place);
            if (t0 < until) {       // the song, up to the first clip
                if (t1 > until) m_cutAt = until;
                collectEvents(t0, std::min(t1, until), n, tps);
                if (t1 >= until) endSounding(std::max(0, split - 1));
                m_cutAt = -1;
                renderAudioClips(t0, 0, split, tps);
            }
            renderFrozen(t0, 0, n, tps, t1 <= until);
            renderLaunched(t0, t1, n, tps);
            endMissedNotes(t0);
            m_position = t1;
        } else {
            m_parts[0] = { 0, n, t0, tps, m_pass };
            automation::apply(m_project, t0, true, place);
            collectEvents(t0, t1, n, tps);
            renderAudioClips(t0, 0, n, tps);
            renderFrozen(t0, 0, n, tps, true);
            m_position = t1;
            // A beat more than the section: the microphone is late
            if (m_punching && t1 >= m_recordTo + m_project.meter.beatTicks()) m_punchOver = true;
        }
    }

    m_vibrato += 5.5 * n / m_sr;
    m_vibrato -= std::floor(m_vibrato);
    if (!running) renderFrozen(t0, 0, n, tps, false);
    if (realtime) rollNotes(n, tps, running);

    // Instruments: each track renders into its own mixer slot
    NoteClock clock;
    clock.playing = running;
    clock.ending = m_exporting && !m_playing;
    clock.scaleRoot = m_project.scaleRoot;
    clock.scale = m_project.scale;
    clock.barTicks = m_project.meter.barTicks();
    clock.ticksPerSecond = map.bpmAt(t0) / 60.0 * PPQ;
    TransportInfo ti { map.bpmAt(t0), t0 / PPQ, running, m_offline, m_project.meter.beats, m_project.meter.unit };
    m_transport = ti;
    int jobs = 0;
    for (int i = 0; i + 1 < slotCount; ++i)
        if (instrumentOf(m_project.tracks[size_t(i)])) m_jobs[size_t(jobs++)] = i;
    share(jobs, [&](int job) {
        const int i = m_jobs[size_t(job)];
        const Track& t = m_project.tracks[size_t(i)];
        InstrumentRT& rt = *instrumentOf(t);
        auto& ev = rt.events;
        NoteChain::sort(ev);
        applyNoteEffects(rt, t, clock);
        // The tuning of the song, on top of that of the note. Not for drums, nor for slices: their keys are not pitches
        const bool sliced = t.type == InstrumentType::Sampler && t.params.size() > size_t(SamplerP::Slices) && t.params[SamplerP::Slices] >= 0.5f;
        if (!rt.drums && !sliced && !m_project.tuning.usual()) for (NoteEvent& e : ev) if (e.on) e.tune += m_project.tuning.offset(e.key);
        float* L = rt.bufL.data();
        float* R = rt.bufR.data();
        std::fill_n(L, n, 0.f);
        std::fill_n(R, n, 0.f);
        applyBend(rt, t);
        if (const bool outside = !t.machine.isEmpty(); outside != rt.outside) {
            rt.outside = outside;       // the end of a note would go to the other one
            if (rt.inst) rt.inst->allNotesOff();
            if (rt.plugin) rt.plugin->allNotesOff();
        }
        if (rt.outside) return;         // its notes leave the computer, see playMachine
        if (rt.inst) {
            if (ev.empty() && rt.inst->isSilent()) return;
            if (auto* kit = pads::is(t) ? dynamic_cast<DrumPadsInstrument*>(rt.inst.get()) : nullptr) {
                DrumPadsInstrument::Places places;
                for (int s = 1; s < slotCount; ++s)
                    if (const Track& o = m_project.tracks[size_t(s - 1)]; o.outputOf == t.id && o.outputPair >= 1 && o.outputPair <= pads::COUNT)
                        if (auto& place = places[size_t(o.outputPair - 1)]; !place.l) place = { m_bus[size_t(s)][0].data(), m_bus[size_t(s)][1].data() };
                kit->setPlaces(places);
            }
            rt.inst->process(L, R, n, ev, t);
        } else if (rt.plugin) {
            if (rt.native) pushParams(*rt.plugin, rt.sent, t.params, instrumentParams(t.type));
            else {
                pushExposed(*rt.plugin, rt.sentExposed, t.exposed);
                std::array<PluginInstance::Listener, PluginInstance::MAX_LISTENERS> others;
                size_t count = 0;
                for (int s = 1; s < slotCount && count < others.size(); ++s)
                    if (const Track& o = m_project.tracks[size_t(s - 1)]; o.outputOf == t.id) others[count++] = { o.outputPair, m_bus[size_t(s)][0].data(), m_bus[size_t(s)][1].data() };
                rt.plugin->hearOutputs(others.data(), count);
            }
            const bool written = m_capturePlayed && t.id == m_captureTrack;
            if (written) { m_pluginNotes.clear(); rt.plugin->hearNotes(&m_pluginNotes); }
            rt.plugin->process(L, R, n, ev, ti);
            rt.plugin->hearOutputs(nullptr, 0);
            if (written) {
                rt.plugin->hearNotes(nullptr);
                for (const NoteEvent& e : m_pluginNotes) m_capturePlayed->push_back({ (ti.ppqPosition + e.offset * ti.bpm / 60.0 / m_sr) * PPQ, e.on, e.key, e.velocity });
            }
        } else return;
        float* dl = m_bus[size_t(i + 1)][0].data();
        float* dr = m_bus[size_t(i + 1)][1].data();
        for (int k = 0; k < n; ++k) { dl[k] += L[k]; dr[k] += R[k]; }
    });

    // The browser preview goes straight to the master
    if (m_previewLeft > 0 && !m_exporting) {
        const Sample& s = *m_preview;
        const int frames = s.frames(), fade = std::min(frames / 2, int(m_sr * 0.004f));
        if (m_previewInTime && running) {
            // where the loop would be had it played since the start of the song
            const double at = std::fmod((t0 - m_routing.arrival(0) * tps) / tps, double(frames));
            m_previewPos = std::clamp(int(at < 0 ? at + frames : at), 0, frames - 1);
        }
        m_previewInTime = false;
        const float volume = m_previewVolume;
        float* dl = m_bus[0][0].data();
        float* dr = m_bus[0][1].data();
        for (int i = 0; i < n && m_previewLeft > 0; ++i, --m_previewLeft, ++m_previewDone) {
            // taken in the middle, it starts and ends without a click
            const float in = m_previewPos == m_previewDone ? 1.f : std::min(1.f, float(m_previewDone) / float(fade));
            const float g = volume * std::min(in, std::min(1.f, float(m_previewLeft) / float(std::max(1, fade))));
            dl[i] += s.left[size_t(m_previewPos)] * g;
            dr[i] += s.right[size_t(m_previewPos)] * g;
            if (++m_previewPos >= frames) m_previewPos = 0;
        }
        if (m_previewLeft <= 0) m_previewing = false;
    }

    // Machines outside the computer. Not from the threads that share the tracks: one at a time writes in the feed
    if (realtime && !m_exporting) {
        for (int i = 0; i + 1 < slotCount; ++i)
            if (const Track& t = m_project.tracks[size_t(i)]; !t.machine.isEmpty()) if (InstrumentRT* rt = instrumentOf(t)) playMachine(*rt, t, i + 1);
        m_soundAt += n / double(m_sr);
    }

    if (!m_exporting) renderInstrumentPreview(n);

    processMixer(n);

    // The metronome is over the song, not in it: neither changed nor measured by the master
    if (((m_metronome && running && (!m_click.onlyRecording || m_recording)) || countIn) && !m_exporting) {
        // the song is late by the delay of its plugins: so are the clicks
        const double late = m_routing.departure(0) * tps;
        for (int i = 0; i < n; ++i) {
            // the count-in has bars of its own, before the start position
            const double tick = (countIn ? m_click.countIn * m_project.meter.barTicks() - std::max(0, m_countIn.load() - i) * tps : t0 + i * tps) - late;
            if (tick >= 0 && std::fmod(tick, double(m_project.meter.beatTicks())) < tps) {
                // the first beat stands out, and in 6/8 the two others of each group of three step back
                const bool pulse = std::fmod(tick, double(m_project.meter.pulseTicks())) < tps;
                m_metroEnv = pulse ? 1.0 : 0.4;
                m_metroFreq = std::fmod(tick, double(m_project.meter.barTicks())) < tps ? 1600.0 : 1000.0;
            } else if (m_click.halves && tick >= 0 && std::fmod(tick, m_project.meter.beatTicks() / 2.0) < tps) {
                m_metroEnv = 0.3;
                m_metroFreq = 800.0;
            }
            if (m_metroEnv > 1e-3) {
                const float s = clickSample();
                m_outL[m_outPos + i] += s;
                m_outR[m_outPos + i] += s;
            }
        }
    }
    if (countIn && (m_countIn -= n) <= 0) { m_countIn = 0; m_recording = true; }
}

// The notes of this block, for the machine of the track. They leave when the rest of the block is heard
void AudioEngine::playMachine(InstrumentRT& rt, const Track& t, int slot) {
    const int out = m_routing.output(slot);
    const bool heard = !m_routing.muted(slot) && (out < 0 || m_routing.open(slot, out));
    const double begins = m_soundAt + m_routing.arrival(0) / double(m_sr) + t.delay * 0.001;
    const int wheel = m_wheelTrack.load();
    const bool played = wheel && (wheel == t.id || wheel == t.notesFrom);
    // As nearly every machine: two semitones at the end of the wheel
    const float bend = std::clamp((t.bend + (played ? m_wheelBend.load() : 0.f)) / 2.f, -1.f, 1.f), modulation = played ? m_wheelModulation.load() : 0.f;
    if (bend != rt.machineBend) m_machines.push({ MachineEvent::Bend, t.id, 0, 0, rt.machineBend = bend, played ? MachineEvent::NOW : begins });
    if (modulation != rt.machineModulation) m_machines.push({ MachineEvent::Modulation, t.id, 0, 0, rt.machineModulation = modulation });
    for (const NoteEvent& e : rt.events) {
        if (e.on && !heard) continue;
        m_machines.push({ e.on ? MachineEvent::On : MachineEvent::Off, t.id, std::clamp(e.key, 0, 127), e.voiceTag, e.velocity, e.live ? MachineEvent::NOW : std::max(0.0, begins + e.offset / double(m_sr)) });
    }
}

// Pitch bend of the track, plus the wheels of the keyboard that plays it
void AudioEngine::applyBend(InstrumentRT& rt, const Track& t) {
    const int wheel = m_wheelTrack.load();
    const bool played = !m_exporting && wheel && (wheel == t.id || wheel == t.notesFrom);
    const float modulation = played ? m_wheelModulation.load() : 0.f;
    float bend = t.bend + (played ? m_wheelBend.load() : 0.f);
    const int own = rt.plugin && !rt.native ? rt.plugin->controllerParameter(kModulationWheel) : -1;
    if (own >= 0) {
        if (modulation != rt.sentModulation) { rt.sentModulation = modulation; rt.plugin->setParameter(own, modulation); }
    } else if (modulation > 0.f) {
        bend += 0.5f * modulation * float(std::sin(m_vibrato * TWO_PI));
    }
    const float pressure = played ? m_wheelPressure.load() : 0.f;
    if (rt.plugin && !rt.native && pressure != rt.sentPressure) {
        rt.sentPressure = pressure;
        if (const int param = rt.plugin->controllerParameter(kPressure); param >= 0) rt.plugin->setParameter(param, pressure);
    }
    if (rt.inst) { rt.inst->setBend(bend); return; }
    if (!rt.plugin || bend == rt.sentBend) return;
    // Plugins from elsewhere choose what the end of the wheel is: two semitones for nearly all of them
    const int id = rt.native ? kBendParamId : rt.plugin->controllerParameter(kPitchWheel);
    const float range = rt.native ? 12.f : 2.f;
    if (id >= 0) rt.plugin->setParameter(id, std::clamp(0.5f + bend / (2 * range), 0.f, 1.f));
    rt.sentBend = bend;
}

void AudioEngine::applyNoteEffects(InstrumentRT& rt, const Track& t, NoteClock clock) {
    if (rt.notes.takeChanged(t.noteEffects)) {
        if (rt.inst) rt.inst->allNotesOff();
        if (rt.plugin) rt.plugin->allNotesOff();
    }
    if (rt.notes.active() && rt.notes.follows(t.noteEffects)) rt.notes.process(rt.events, t.noteEffects, m_parts.data(), m_partCount, clock);
}

void AudioEngine::collectEvents(double t0, double t1, int n, double tps) {
    if (n <= 0 || t1 <= t0) return;
    for (auto& c : m_project.clips) {
        if (c.type != ClipType::Notes || !isPlayed(c)) continue;
        if (c.start >= t1 || c.start + c.length <= t0 - 1) continue;
        // Its notes are played again, by hand
        if (m_punching && !m_exporting && t1 > m_recordFrom && t0 < m_recordTo && c.track == m_notesTrack) continue;
        const Pattern* p = m_project.pattern(c.patternId);
        if (p) addClipEvents(c, *p, t0, t1, n, tps);
    }
    endMissedNotes(t0);
}

// Does an instrument play the notes of a track: its own, or those of the track it is a layer of
bool AudioEngine::plays(int id, const InstrumentRT& rt, int track) const {
    if (id == track) return true;
    return rt.notesFrom == track && !(m_onlyClip && id == m_captureTrack);      // one clip of a layer is bounced
}

void AudioEngine::sendNote(int track, const NoteEvent& e) {
    for (auto& [id, rt] : m_instruments) if (plays(id, *rt, track)) rt->events.push_back(e);
}

// The song jumps: a note that still sounds would wait for its end for ever
void AudioEngine::endSounding(int offset) {
    for (const SoundingNote& s : m_sounding) sendNote(s.track, { offset, false, s.key, 0.f, false, s.tag });
    m_sounding.clear();
}

void AudioEngine::endMissedNotes(double t0) {
    // Notes whose end was missed (their clip was deleted, muted or moved meanwhile) stop on time
    std::erase_if(m_sounding, [&](const SoundingNote& s) {
        if (s.off >= t0 - 0.001) return false;
        sendNote(s.track, { 0, false, s.key, 0.f, false, s.tag });
        return true;
    });
}

void AudioEngine::addClipEvents(const Clip& c, const Pattern& pat, double t0, double t1, int n, double tps) {
    if (std::none_of(m_instruments.begin(), m_instruments.end(), [&](const auto& i) { return plays(i.first, *i.second, c.track); })) return;
    const int plen = std::max(TICKS_PER_STEP, pat.length);
    const int clipStart = c.start, clipEnd = c.start + c.length;
    // Pattern repetitions touched by the window [t0, t1)
    const double localStart = t0 - clipStart + c.offset;
    const int firstRep = std::max(0, int(std::floor((localStart - plen) / plen)));
    const int lastRep = int(std::floor((t1 - clipStart + c.offset) / plen));
    // The nearest sample, not the one before: cut into blocks one way or another, a song always has
    // its notes at the same place. Two blocks share the same limit, so no note is lost or doubled.
    // (at the tempo of the limit itself, which is the same seen from both blocks)
    const auto half = [&](double tick) { return 0.48 * (tempo().bpmAt(tick) * PPQ / (60.0 * m_sr)); };
    const double from = t0 - half(t0), to = m_cutAt > 0 ? t1 : t1 - half(t1);
    const auto here = [&](double tick) { return tick >= from && tick < to; };
    const auto sampleOf = [&](double tick) { return std::clamp(int(std::floor((tick - t0) / tps + 0.48)), 0, std::max(0, n - 1)); };
    const float swingTicks = pat.swing * TICKS_PER_STEP * 0.66f;
    for (int rep = firstRep; rep <= lastRep; ++rep) {
        const double repBase = double(clipStart) - c.offset + double(rep) * plen;
        for (size_t ni = 0; ni < pat.notes.size(); ++ni) {
            const Note& note = pat.notes[ni];
            if (note.start >= plen || note.mute) continue;
            double nStart = repBase + note.start;
            if (swingTicks > 0 && note.start % (2 * TICKS_PER_STEP) == TICKS_PER_STEP) nStart += swingTicks;
            // A note may ring after the end of its pattern, and swing pushes all of it back
            const double nEnd = nStart + note.length;
            if (nEnd <= t0 - 1 && nStart < t0) continue;
            if (nStart >= t1) continue;
            // Drawn once for each repeat, from what identifies it: the same answer in every block
            if (note.chance < 1.f) {
                uint32_t h = uint32_t(c.id) * 2654435761u ^ uint32_t(rep) * 2246822519u ^ uint32_t(ni) * 3266489917u ^ m_pass * 668265263u;
                h = (h ^ (h >> 15)) * 2246822519u;
                h = (h ^ (h >> 13)) * 3266489917u;
                h ^= h >> 16;
                if (float(h) * (1.f / 4294967296.f) >= note.chance) continue;
            }
            // Whose turn it is takes some looking around: only when it matters, for the notes that begin or end here
            int turn = -1;
            const auto itsTurn = [&] {
                if (note.every == 1) return true;
                if (turn < 0) turn = turns::plays(note, m_liveOn ? rep : turns::timesBefore(m_project, c, rep, m_loops));
                return turn == 1;
            };
            const int rolls = std::max(1, note.roll);
            const double sub = double(note.length) / rolls;
            for (int r = 0; r < rolls; ++r) {
                const double on = nStart + r * sub;
                double off = on + (rolls > 1 ? sub * 0.85 : note.marks & Note::Staccato ? sub * 0.5 : sub);
                if (on < clipStart || on >= clipEnd) continue;
                off = std::min(off, double(clipEnd));
                const int tag = int((uint32_t(c.id) * 2654435761u) ^ (uint32_t(rep) * 40503u) ^ (uint32_t(ni) << 8) ^ uint32_t(r)) & 0x7fffffff;
                const float vel = note.velocity * (rolls > 1 ? (0.75f + 0.25f * float(r + 1) / rolls) : 1.f) * (note.marks & Note::Accent ? 1.25f : 1.f);
                const int key = std::clamp(note.key + c.transpose, 0, 127);
                auto stop = [&](int offset) {
                    sendNote(c.track, { offset, false, key, 0.f, false, tag });
                    std::erase_if(m_sounding, [&](const SoundingNote& s) { return s.tag == tag; });
                };
                if (here(on) && itsTurn()) {
                    sendNote(c.track, { sampleOf(on), true, key, std::min(vel, 1.f), note.slide, tag, false, note.pan, note.fine / 100.f });
                    if (m_sounding.size() < m_sounding.capacity()) m_sounding.push_back({ c.track, key, tag, off });
                }
                if (here(off)) { if (itsTurn()) stop(sampleOf(off)); }
                else if (m_cutAt > 0 && on < m_cutAt && off >= m_cutAt && itsTurn()) stop(std::max(0, n - 1));
            }
        }
    }
}

void AudioEngine::renderAudioClips(double t0, int at, int n, double tps) {
    if (n <= 0) return;
    for (const Clip& c : m_project.clips) {
        if (c.type != ClipType::Audio || !isPlayed(c) || isTaping(c.track)) continue;
        const int end = c.start + c.length;
        if (!m_punching || c.start >= m_recordTo || end <= m_recordFrom || std::find(m_punchTracks.begin(), m_punchTracks.end(), c.track) == m_punchTracks.end()) {
            renderAudioClip(c, t0, at, n, tps);
            continue;
        }
        // The part that is being sung again is not heard
        Clip part = c;
        part.fadeIn = part.fadeOut = 0;
        if (c.start < m_recordFrom) { part.length = m_recordFrom - c.start; renderAudioClip(part, t0, at, n, tps); }
        if (end > m_recordTo) { part.start = m_recordTo; part.offset = c.offset + m_recordTo - c.start; part.length = end - m_recordTo; renderAudioClip(part, t0, at, n, tps); }
    }
}

const Clip* AudioEngine::joint(const Clip& c, bool after) const {
    // A clip launched by hand is a copy, somewhere else in time
    const auto& all = m_project.clips;
    if (all.empty() || &c < &all.front() || &c > &all.back()) return nullptr;
    for (const Clip& o : all)
        if (o.track == c.track && (after ? cuts::seamless(c, o) : cuts::seamless(o, c)) && isPlayed(o)) return &o;
    return nullptr;
}

void AudioEngine::renderClips(const std::vector<int>& ids, int from, int to, std::vector<float>& L, std::vector<float>& R) {
    if (m_project.structureVersion != m_syncedVersion) syncRuntime();
    long long total;
    { auto g = m_project.lock(); total = std::llround(m_project.tempoMap().secondsBetween(from, to) * m_sr); }
    L.assign(size_t(std::max(0ll, total)), 0.f);
    R = L;
    for (long long done = 0; done < total;) {
        const int n = int(std::min<long long>(SUB_BLOCK, total - done));
        auto g = m_project.lock();          // between two blocks of the song
        const TempoMap& map = tempo();
        const double t0 = map.constant() ? from + double(done) * map.bpmAt(from) * PPQ / (60.0 * m_sr) : map.after(from, double(done) / m_sr);
        const double tps = map.bpmAt(t0) * PPQ / (60.0 * m_sr);
        for (const int id : ids) {
            const Clip* c = m_project.clip(id);
            const int slot = c ? slotOf(c->track) : 0;
            if (slot <= 0) continue;
            auto& bus = m_bus[size_t(slot)];
            std::fill_n(bus[0].begin(), n, 0.f);
            std::fill_n(bus[1].begin(), n, 0.f);
            renderAudioClip(*c, t0, 0, n, tps);
            for (int i = 0; i < n; ++i) { L[size_t(done + i)] += bus[0][size_t(i)]; R[size_t(done + i)] += bus[1][size_t(i)]; }
        }
        done += n;
    }
}

void AudioEngine::renderAudioClip(const Clip& c, double t0, int at, int n, double tps) {
    if (n <= 0) return;
    const TempoMap& map = tempo();
    const auto samples = [&](double from, double to) { return map.constant() ? (to - from) * (1.0 / tps) : map.secondsBetween(from, to) * m_sr; };
    const int fade = std::max(1, int(m_sr * 0.003f));
    const double t1 = t0 + n * tps;
    if (c.start >= t1 || c.start + c.length <= t0) return;
    const int slot = slotOf(c.track);
    if (slot <= 0 || m_frozen.count(c.track)) return;
    auto it = m_audioClips.find(c.id);
    if (it == m_audioClips.end()) return;
    const Sample& s = *it->second;
    float* dl = m_bus[size_t(slot)][0].data() + at;
    float* dr = m_bus[size_t(slot)][1].data() + at;
    const double clipLenSamples = samples(c.start, c.start + c.length);
    // Counted in whole samples from the block's first one: rounding each position by itself
    // would now and then play a sample twice, or skip one. (0.48: far from the halves that
    // round tempos give, so that a tiny error never changes the result from block to block)
    const long long first = (long long)(std::floor(samples(c.start, t0) + 0.48));
    // The place in the sound, from where it would begin: the same for all the parts it is cut into
    const long long origin = (long long)(std::floor(samples(c.start - c.offset, t0) + 0.48));
    const bool skipped = c.offset > 0;
    // Cut in two, a sound is still the same sound: no fade at the joint, and not a sample twice
    const bool begins = skipped && first < fade && first + n > 0 && !joint(c, false);
    const Clip* next = clipLenSamples - double(first + n) < fade ? joint(c, true) : nullptr;
    const long long over = next ? (long long)(std::floor(samples(next->start, t0) + 0.48)) : 0;
    // The volume line, read every 32 samples of the sound and straight in between: the same however the song is cut in blocks
    constexpr long long STRIDE = 32;
    const bool line = !c.points.empty();
    long long read = -1;
    float line0 = 1.f, line1 = 1.f;
    const auto lineAt = [&](long long rel) { return cuts::lineGain(automation::valueAt(c.points, c.offset + (map.constant() ? double(rel) * tps : t0 - c.start + double(rel - first) * tps))); };
    for (int i = 0; i < n; ++i) {
        const long long rel = first + i, idx = origin + i;
        if (rel < 0) continue;
        if ((next ? over + i >= 0 : double(rel) >= clipLenSamples) || idx >= s.frames()) break;
        if (idx < 0) continue;
        float g = c.gain;
        if (line) {
            const long long at = idx - idx % STRIDE;        // counted in the sound: the same in both parts of a cut
            if (at != read) { read = at; line0 = lineAt(at - origin + first); line1 = lineAt(at + STRIDE - origin + first); }
            g *= line0 + (line1 - line0) * float(idx - at) / float(STRIDE);
        }
        if (begins && rel < fade) g *= float(rel) / float(fade);     // the start of the sound itself keeps its attack
        const double remain = clipLenSamples - double(rel);
        if (!next && remain < fade) g *= float(remain / fade);
        // equal-power curves: overlapping fades keep the level
        const double in = map.constant() ? double(rel) * tps : t0 - c.start + i * tps, left = c.length - in;
        if (c.fadeIn > 0 && in < c.fadeIn) g *= float(std::sin(in / c.fadeIn * TWO_PI / 4));
        if (c.fadeOut > 0 && left < c.fadeOut) g *= float(std::sin(left / c.fadeOut * TWO_PI / 4));
        dl[i] += s.left[size_t(idx)] * g;
        dr[i] += s.right[size_t(idx)] * g;
    }
}

// Plays the recordings of the frozen tracks. A jump in time fades the new place in while what was
// heard dies away from its last value.
void AudioEngine::renderFrozen(double t0, int at, int n, double tps, bool playing) {
    if (n <= 0) return;
    const float decay = std::exp(-1.f / (0.002f * m_sr)), rise = 1.f / (0.003f * m_sr);
    for (auto& [id, rt] : m_frozen) {
        const int slot = slotOf(id);
        if (slot <= 0) continue;
        float* dl = m_bus[size_t(slot)][0].data() + at;
        float* dr = m_bus[size_t(slot)][1].data() + at;
        const long long first = (long long)std::floor((tempo().constant() ? t0 / tps : tempo().secondsAt(t0) * m_sr) + 0.48);
        if (!playing || first != rt.next) {
            rt.restL += rt.l;
            rt.restR += rt.r;
            rt.l = rt.r = 0;
            // the very beginning of the song needs no fade
            rt.fade = first == 0 ? 1.f : 0.f;
        }
        rt.next = playing ? first + n : -1;
        for (int i = 0; i < n; ++i) {
            const long long k = first + i;
            if (playing) {
                const bool in = rt.sample && k >= 0 && k < rt.sample->frames();
                rt.l = in ? rt.sample->left[size_t(k)] * rt.fade : 0.f;
                rt.r = in ? rt.sample->right[size_t(k)] * rt.fade : 0.f;
                rt.fade = std::min(1.f, rt.fade + rise);
            }
            dl[i] += rt.l + rt.restL;
            dr[i] += rt.r + rt.restR;
            rt.restL *= decay;
            rt.restR *= decay;
        }
        if (std::abs(rt.restL) + std::abs(rt.restR) < 1e-6f) rt.restL = rt.restR = 0;
    }
}

// Samples a slot put out earlier: the block being mixed, `delay` samples ago
void AudioEngine::remember(History& h, const float* L, const float* R, int n) const {
    for (int i = 0; i < n; ++i) {
        const size_t k = (m_historyAt + unsigned(i)) % HISTORY;
        h[0][k] = std::isfinite(L[i]) ? L[i] : 0.f;     // a plugin that misbehaves is not heard on the buses
        h[1][k] = std::isfinite(R[i]) ? R[i] : 0.f;
    }
}

void AudioEngine::readDelayed(const History& h, int delay, int n, float* L, float* R) const {
    const unsigned from = m_historyAt - unsigned(std::min(delay, HISTORY - SUB_BLOCK));
    for (int i = 0; i < n; ++i) {
        const size_t k = (from + unsigned(i)) % HISTORY;
        L[i] = h[0][k];
        R[i] = h[1][k];
    }
}

// What plays a track or an effect. While a change is being loaded, what is ready goes on: nullptr for
// what is new, or is about to be replaced by something else
AudioEngine::InstrumentRT* AudioEngine::instrumentOf(const Track& t) const {
    if (!t.isInstrument()) return nullptr;
    const auto it = m_instruments.find(t.id);
    if (it == m_instruments.end() || it->second->type != t.type) return nullptr;
    return t.type == InstrumentType::Vst3 && it->second->pluginPath != t.pluginPath ? nullptr : it->second.get();
}
AudioEngine::EffectRT* AudioEngine::effectOf(const EffectSlot& e) const {
    const auto it = m_effects.find(e.uid);
    if (it == m_effects.end() || !it->second->plugin || it->second->type != e.type) return nullptr;
    return e.type == EffectType::Vst3 && it->second->pluginPath != e.pluginPath ? nullptr : it->second.get();
}

// The slots of the mixer are numbered in the order of the tracks: when it changes, what each track
// left there (its gains, its last samples) goes with it. Nothing is allocated
void AudioEngine::followTracks() {
    const int count = std::min(int(m_project.tracks.size()) + 1, MAX_TRACKS);
    const auto idAt = [&](int slot) { return slot ? m_project.tracks[size_t(slot - 1)].id : MASTER_ID; };
    const auto bring = [&](int from, int to) {      // the ones between them move by one
        const auto turn = [&](auto& list) { std::rotate(list.begin() + to, list.begin() + from, list.begin() + from + 1); };
        turn(m_slotTracks);
        turn(m_gains);
        turn(m_slotOut);
        if (from < int(m_history.size())) turn(m_history);
    };
    for (int s = 0; s < count; ++s) {
        const int id = idAt(s), known = int(m_slotTracks.size());
        if (s < known && m_slotTracks[size_t(s)] == id) continue;
        int from = s;
        while (from < known && m_slotTracks[size_t(from)] != id) ++from;
        if (from == known) {                        // a new track: in a slot that is free, and empty
            if (known == MAX_TRACKS) from = known - 1; else m_slotTracks.push_back(id);
            m_slotTracks[size_t(from)] = id;
            m_gains[size_t(from)] = {};
            for (auto& side : m_slotOut[size_t(from)]) std::fill(side.begin(), side.end(), 0.f);
            if (from < int(m_history.size())) for (auto& side : m_history[size_t(from)]) std::fill(side.begin(), side.end(), 0.f);
        }
        if (from != s) bring(from, s);
    }
    m_slotTracks.resize(size_t(count));
}

void AudioEngine::updateRouting(int slotCount) {
    std::array<int, MAX_TRACKS> latency {}, shift {};
    const auto effects = [&](const Track& t) {
        int sum = 0;
        if (m_frozen.count(t.id) || (!m_offline && t.id == m_bare)) return sum;
        for (const auto& e : t.effects) if (const EffectRT* rt = e.bypass ? nullptr : effectOf(e)) sum += rt->latency;
        return sum;
    };
    latency[0] = effects(m_project.master);
    for (int s = 1; s < slotCount; ++s) {
        const Track& t = m_project.tracks[size_t(s - 1)];
        latency[size_t(s)] = effects(t);
        // (an output of a plugin is as late as the plugin, that plays on another track)
        const Track* player = t.outputOf ? m_project.track(t.outputOf) : &t;
        if (const InstrumentRT* rt = player ? instrumentOf(*player) : nullptr) latency[size_t(s)] += rt->latency;
        if (int(m_history.size()) >= slotCount) shift[size_t(s)] = int(std::lround(t.delay * 0.001f * m_sr));
    }
    const bool history = int(m_history.size()) >= slotCount;
    std::array<bool, MAX_TRACKS> canWait {};
    m_ears.clear();
    const auto listen = [&](const Track& t, int slot) {
        canWait[size_t(slot)] = history && (slot == 0 || (t.kind == TrackKind::Bus && !t.outputOf) || m_waiting.count(t.id));
        if (m_frozen.count(t.id) || (!m_offline && t.id == m_bare)) return;
        int ahead = latency[size_t(slot)] - effects(t);
        for (const auto& e : t.effects) {
            const EffectRT* rt = e.bypass ? nullptr : effectOf(e);
            if (!rt) continue;
            if (rt->sidechain >= 0 && size_t(rt->sidechain) < e.params.size())
                if (const int from = int(e.params[size_t(rt->sidechain)]); from > 0 && from < slotCount && from != slot) m_ears.push_back({ from, slot, ahead });
            ahead += rt->latency;
        }
    };
    listen(m_project.master, 0);
    for (int s = 1; s < slotCount; ++s) listen(m_project.tracks[size_t(s - 1)], s);
    m_routing.update(m_project, latency, shift, m_ears, canWait, slotCount);
}

// Mixer: tracks (effects, fader, pan) → buses → master. Bus tracks run after the other
// tracks, in the order of their routing, wherever they are in the list.
void AudioEngine::processMixer(int n) {
    const int slotCount = std::min(int(m_project.tracks.size()) + 1, MAX_TRACKS);
    const bool history = int(m_history.size()) >= slotCount;

    const TransportInfo& ti = m_transport;
    static const std::vector<NoteEvent> noEvents;
    auto runEffects = [&](Track& tr, int slot) {
        float* L = m_bus[size_t(slot)][0].data();
        float* R = m_bus[size_t(slot)][1].data();
        if (m_frozen.count(tr.id)) return;      // they are in the recording
        if (!m_offline && tr.id == m_bare) {
            const float to = m_bareGain;
            for (int i = 0; i < n; ++i) { L[i] *= to; R[i] *= to; }
            return;
        }
        const bool measured = !m_offline && tr.id == m_measured;
        const int turn = m_measureTurn;
        if (measured) m_chain.enter(L, R, n, float(m_sr), turn);
        std::array<std::array<float, SUB_BLOCK>, 2> side;
        int now = m_routing.departure(slot);    // delay of the signal at each point of the chain
        for (const auto& e : tr.effects) if (const EffectRT* rt = e.bypass ? nullptr : effectOf(e)) now -= rt->latency;
        for (auto& e : tr.effects) {
            EffectRT* loaded = e.bypass ? nullptr : effectOf(e);
            if (!loaded) continue;
            EffectRT& rt = *loaded;
            const float* sideL = nullptr;
            const float* sideR = nullptr;
            if (rt.native) {
                pushParams(*rt.plugin, rt.sent, e.params, effectParams(e.type));
                if (rt.sidechain >= 0 && size_t(rt.sidechain) < e.params.size()) {
                    // Sidechain source: the track with that number (its output from this or the previous block)
                    const int src = int(e.params[size_t(rt.sidechain)]);
                    if (src > 0 && src < slotCount && src != slot) {
                        sideL = m_slotOut[size_t(src)][0].data();
                        sideR = m_slotOut[size_t(src)][1].data();
                        if (const int wait = now - m_routing.departure(src); wait > 0 && history && (m_routing.ready(src, slot) || wait >= SUB_BLOCK)) {
                            readDelayed(m_history[size_t(src)], wait, n, side[0].data(), side[1].data());
                            sideL = side[0].data();
                            sideR = side[1].data();
                        }
                    }
                }
            } else pushExposed(*rt.plugin, rt.sentExposed, e.exposed);
            if (measured) rt.loudness.enter(L, R, n, float(m_sr), turn);
            rt.part.enter(L, R, n, e.amount, e.part, e.split, float(m_sr));
            rt.plugin->process(L, R, n, noEvents, ti, sideL, sideR);
            rt.part.leave(L, R, n);
            if (measured) rt.loudness.leave(L, R, n, float(m_sr));
            const float trim = e.trim == 0.f ? 1.f : dsp::dbToGain(e.trim), from = rt.trim < 0 ? trim : rt.trim;
            if (trim != 1.f || from != 1.f) for (int i = 0; i < n; ++i) { const float g = from + (trim - from) * float(i + 1) / float(n); L[i] *= g; R[i] *= g; }
            rt.trim = trim;
            now += rt.latency;
            if (rt.native) rt.reduction = float(rt.plugin->outputValue(kMeterParamId) * 48.0);
        }
        if (measured) m_chain.leave(L, R, n, float(m_sr));
    };
    // The voice of the singer, on its track; on the master when that will be made for the recording
    if (!m_offline && hasInput()) for (auto& t : m_takings) {
        if (t->source) continue;
        int slot = 0;
        for (int s = 1; s < slotCount; ++s) if (m_project.tracks[size_t(s - 1)].id == t->track) slot = s;
        t->live.pull(m_bus[size_t(slot)][0].data(), m_bus[size_t(slot)][1].data(), n, m_monitoring && m_recordArmed, m_bufferSize, 256, m_sr);
    }
    const float step = 1.f / float(n);
    std::array<float, SUB_BLOCK> lateL, lateR, beforeL, beforeR;
    // Adds a slot to another one, in time with what else goes there, sliding from one gain to the next.
    // waited: the delay of the last block, -1 when there was none. tap: what to hear instead of the slot
    auto feed = [&](int from, int to, float g0, float g1, int& waited, const History* tap = nullptr) {
        const int wait = history || tap ? m_routing.delay(from, to) : 0, before = waited < 0 ? wait : waited;
        waited = wait;
        if (g0 <= 0.f && g1 <= 0.f) return;
        const float* sl = m_slotOut[size_t(from)][0].data();
        const float* sr = m_slotOut[size_t(from)][1].data();
        if (tap || ((wait > 0 || before > 0) && history)) {
            const History& h = tap ? *tap : m_history[size_t(from)];
            readDelayed(h, wait, n, lateL.data(), lateR.data());
            sl = lateL.data();
            sr = lateR.data();
            if (before != wait) {       // from one place to the other
                readDelayed(h, before, n, beforeL.data(), beforeR.data());
                for (int i = 0; i < n; ++i) {
                    const float k = float(i + 1) * step;
                    lateL[size_t(i)] = beforeL[size_t(i)] + (lateL[size_t(i)] - beforeL[size_t(i)]) * k;
                    lateR[size_t(i)] = beforeR[size_t(i)] + (lateR[size_t(i)] - beforeR[size_t(i)]) * k;
                }
            }
        }
        float* dl = m_bus[size_t(to)][0].data();
        float* dr = m_bus[size_t(to)][1].data();
        for (int i = 0; i < n; ++i) {
            const float g = g0 + (g1 - g0) * float(i + 1) * step;
            dl[i] += sl[i] * g;
            dr[i] += sr[i] * g;
        }
    };
    // One track before its fader, kept for whoever renders it
    const auto capture = [&](const Track& tr, int slot) {
        if (!m_captureL || tr.id != m_captureTrack) return;
        const auto& in = m_bus[size_t(slot)];
        m_captureL->insert(m_captureL->end(), in[0].begin(), in[0].begin() + n);
        m_captureR->insert(m_captureR->end(), in[1].begin(), in[1].begin() + n);
    };
    // What a track sounds like after its effects, its fader and its pan: several at the same time
    auto play = [&](Track& tr, int slot) {
        // An effect listens to a track that is late: this one waits for it
        if (const auto own = m_waiting.find(tr.id); own != m_waiting.end()) {
            float* L = m_bus[size_t(slot)][0].data();
            float* R = m_bus[size_t(slot)][1].data();
            remember(own->second, L, R, n);
            const int wait = m_routing.held(slot), before = std::exchange(m_gains[size_t(slot)].held, wait);
            if (wait > 0 || before > 0) {
                readDelayed(own->second, wait, n, L, R);
                if (before >= 0 && before != wait) {
                    std::array<float, SUB_BLOCK> l, r;
                    readDelayed(own->second, before, n, l.data(), r.data());
                    for (int i = 0; i < n; ++i) {
                        const float k = float(i + 1) * step;
                        L[i] = l[size_t(i)] + (L[i] - l[size_t(i)]) * k;
                        R[i] = r[size_t(i)] + (R[i] - r[size_t(i)]) * k;
                    }
                }
            }
        }
        runEffects(tr, slot);
        capture(tr, slot);
        if (const auto tap = m_taps.find(tr.id); tap != m_taps.end()) remember(tap->second, m_bus[size_t(slot)][0].data(), m_bus[size_t(slot)][1].data(), n);
        SlotGain& was = m_gains[size_t(slot)];
        const int dest = m_routing.output(slot);
        const bool direct = dest >= 0 && m_routing.open(slot, dest);
        bool heard = direct || dest < 0;    // nowhere: it still drives the effects that listen to it
        for (const auto& sd : tr.sends) if (const int d = m_routing.sendSlot(m_project, slot, sd); d > 0) heard |= m_routing.open(slot, d);

        float g = m_routing.muted(slot) || !heard ? 0.f : faderGain(tr.volume), pl, pr;
        panGains(tr.pan, pl, pr);
        const float gl = g * pl, gr = g * pr;
        const float l0 = was.l < 0 ? gl : was.l, r0 = was.r < 0 ? gr : was.r;
        const float* L = m_bus[size_t(slot)][0].data();
        const float* R = m_bus[size_t(slot)][1].data();
        float* oL = m_slotOut[size_t(slot)][0].data();
        float* oR = m_slotOut[size_t(slot)][1].data();
        float pkL = 0, pkR = 0;
        for (int i = 0; i < n; ++i) {
            const float k = float(i + 1) * step;
            float l = L[i] * (l0 + (gl - l0) * k), r = R[i] * (r0 + (gr - r0) * k);
            if (!std::isfinite(l)) l = 0;     // a plugin that misbehaves is not heard on the buses
            if (!std::isfinite(r)) r = 0;
            oL[i] = l; oR[i] = r;
            pkL = std::max(pkL, std::abs(l));
            pkR = std::max(pkR, std::abs(r));
        }
        was.l = gl;
        was.r = gr;
        if (history) remember(m_history[size_t(slot)], oL, oR, n);
        writeScope(tr.id, oL, oR, n);
        m_peaks[size_t(slot)][0] = std::max(pkL, m_peaks[size_t(slot)][0].load() * 0.92f);
        m_peaks[size_t(slot)][1] = std::max(pkR, m_peaks[size_t(slot)][1].load() * 0.92f);
    };
    // Then where it goes: one after the other, always in the same order
    auto send = [&](Track& tr, int slot) {
        SlotGain& was = m_gains[size_t(slot)];
        const int dest = m_routing.output(slot);
        const bool direct = dest >= 0 && m_routing.open(slot, dest);
        const float out = direct ? 1.f : 0.f;
        feed(slot, std::max(0, dest), was.out < 0 ? out : was.out, out, was.outWait);
        was.out = out;
        for (size_t i = 0; i < tr.sends.size(); ++i) {
            const Send& sd = tr.sends[i];
            const int d = m_routing.sendSlot(m_project, slot, sd);
            if (d <= 0) continue;
            // Before the fader, a mute still silences it
            const auto tap = sd.pre ? m_taps.find(tr.id) : m_taps.end();
            const History* early = tap == m_taps.end() ? nullptr : &tap->second;
            const float level = m_routing.open(slot, d) && !(early && m_routing.muted(slot)) ? sd.level : 0.f;
            const bool known = i < SlotGain::SENDS && was.targets[i] == sd.target;
            int none = -1;
            feed(slot, d, known ? was.sends[i] : level, level, known ? was.waits[i] : none, early);
            if (i < SlotGain::SENDS && !known) was.waits[i] = none;
            if (i < SlotGain::SENDS) { was.sends[i] = level; was.targets[i] = sd.target; }
        }
        if (m_measures && slot > 0 && size_t(slot) < m_measures->size()) (*m_measures)[size_t(slot)].process(m_slotOut[size_t(slot)][0].data(), m_slotOut[size_t(slot)][1].data(), n);
        if (m_stemCapture && size_t(slot) * 2 + 1 < m_stemCapture->size()) {
            auto& sl = (*m_stemCapture)[size_t(slot) * 2];
            auto& sr = (*m_stemCapture)[size_t(slot) * 2 + 1];
            const auto& now = m_slotOut[size_t(slot)];
            if (direct) {
                sl.insert(sl.end(), now[0].begin(), now[0].begin() + n);
                sr.insert(sr.end(), now[1].begin(), now[1].begin() + n);
            } else {        // it only feeds a bus in solo: it is not heard by itself, and there is no file
                sl.insert(sl.end(), size_t(n), 0.f);
                sr.insert(sr.end(), size_t(n), 0.f);
            }
        }
    };
    const auto track = [&](int slot) -> Track& { return m_project.tracks[size_t(slot - 1)]; };
    for (int r = 0; r <= m_routing.maxRank(); ++r) {
        // Tracks of the same rank do not feed each other, but a sidechain may read one of them. Each
        // gets a turn, so that who reads and who is read are never played together, and what is
        // heard is the same as when they are played one by one, in the order of the list
        std::array<int, MAX_TRACKS> turn {};
        int last = 0;
        for (int s = 1; s < slotCount; ++s) {
            if (m_routing.rank(s) != r) continue;
            int later[MAX_EFFECTS_PER_TRACK], count = 0;
            for (const auto& e : track(s).effects) {
                const EffectRT* rt = e.bypass ? nullptr : effectOf(e);
                if (!rt || rt->sidechain < 0 || size_t(rt->sidechain) >= e.params.size()) continue;
                const int src = int(e.params[size_t(rt->sidechain)]);
                if (src <= 0 || src >= slotCount || src == s || m_routing.rank(src) != r) continue;
                if (src < s) turn[size_t(s)] = std::max(turn[size_t(s)], turn[size_t(src)] + 1);
                else if (count < MAX_EFFECTS_PER_TRACK) later[count++] = src;
            }
            for (int i = 0; i < count; ++i) turn[size_t(later[i])] = std::max(turn[size_t(later[i])], turn[size_t(s)] + 1);
            last = std::max(last, turn[size_t(s)]);
        }
        for (int now = 0; now <= last; ++now) {
            int jobs = 0;
            for (int s = 1; s < slotCount; ++s) if (m_routing.rank(s) == r && turn[size_t(s)] == now) m_jobs[size_t(jobs++)] = s;
            share(jobs, [&](int job) { const int s = m_jobs[size_t(job)]; play(track(s), s); });
        }
        for (int s = 1; s < slotCount; ++s) if (m_routing.rank(s) == r) send(track(s), s);
    }

    for (int s = 1; s < slotCount && m_taping; ++s) takeFrom(track(s).id, m_slotOut[size_t(s)][0].data(), m_slotOut[size_t(s)][1].data(), n);

    // Master
    Track& m = m_project.master;
    takeFrom(Track::THE_SONG, m_bus[0][0].data(), m_bus[0][1].data(), n);
    runEffects(m, 0);
    capture(m, 0);
    float g = m.muted ? 0.f : faderGain(m.volume), pl, pr;
    panGains(m.pan, pl, pr);
    SlotGain& was = m_gains[0];
    const float gl = g * pl, gr = g * pr, l0 = was.l < 0 ? gl : was.l, r0 = was.r < 0 ? gr : was.r;
    was.l = gl;
    was.r = gr;
    const float* L = m_bus[0][0].data();
    const float* R = m_bus[0][1].data();
    float pkL = 0, pkR = 0;
    for (int i = 0; i < n; ++i) {
        const float k = float(i + 1) * step;
        float l = L[i] * (l0 + (gl - l0) * k), r = R[i] * (r0 + (gr - r0) * k);
        if (!std::isfinite(l)) l = 0;
        if (!std::isfinite(r)) r = 0;
        m_outL[m_outPos + i] = l;
        m_outR[m_outPos + i] = r;
        pkL = std::max(pkL, std::abs(l));
        pkR = std::max(pkR, std::abs(r));
    }
    takeFrom(Track::THE_MASTER, m_outL + m_outPos, m_outR + m_outPos, n);
    m_historyAt += unsigned(n);
    if (ti.playing && !m_exporting) {
        m_loudness.process(m_outL + m_outPos, m_outR + m_outPos, n);
        if ((m_loudWait -= n) <= 0) {           // ten times a second is enough to be read
            m_loudWait = int(m_sr / 10);
            m_loudShort = m_loudness.shortTerm();
            m_loudSong = m_loudness.integrated();
            m_loudPeak = m_loudness.truePeak();
        }
    }
    if (!m_exporting) playReference(n);
    writeScope(MASTER_ID, m_outL + m_outPos, m_outR + m_outPos, n);
    m_peaks[0][0] = std::max(pkL, m_peaks[0][0].load() * 0.92f);
    m_peaks[0][1] = std::max(pkR, m_peaks[0][1].load() * 0.92f);
}

void AudioEngine::setReference(SamplePtr s, float lufs, float peak) {
    auto g = m_project.lock();
    std::swap(m_ref, s);        // the old one is freed after the lock
    m_refLufs = lufs;
    m_refPeak = std::max(0.01f, peak);
    m_refAt = 0;
    m_refFade = 0;
    m_refPlace = 0;
    if (!m_ref) m_refOn = false;
    g.unlock();
}

void AudioEngine::playReference(int n) {
    if (!m_ref || m_ref->frames() < 1) return;
    const Sample& s = *m_ref;
    const size_t frames = size_t(s.frames());
    if (const double to = m_refGoTo.exchange(-1); to >= 0) { m_refAt = std::min(frames - 1, size_t(to * double(frames))); m_refPlace = to; }
    // As loud as the song so far; the last answer is kept until there is another
    float gain = 1.f;
    if (m_refMatch) {
        const float mix = m_loudSong;
        gain = mix > -60.f && m_refLufs > -60.f ? std::min(std::pow(10.f, (mix - m_refLufs) / 20.f), 1.f / m_refPeak) : m_refGainShown.load();
    }
    m_refGainShown = gain;
    const float target = m_refOn ? 1.f : 0.f, step = 1.f / (0.01f * m_sr), smooth = 1.f / (0.05f * m_sr);
    if (target == 0.f && m_refFade == 0.f) { m_refGain = gain; return; }
    for (int i = 0; i < n; ++i) {
        m_refFade += std::clamp(target - m_refFade, -step, step);
        m_refGain += (gain - m_refGain) * smooth;
        float& l = m_outL[m_outPos + i];
        float& r = m_outR[m_outPos + i];
        l = l * (1.f - m_refFade) + s.left[m_refAt] * m_refGain * m_refFade;
        r = r * (1.f - m_refFade) + s.right[m_refAt] * m_refGain * m_refFade;
        if (++m_refAt >= frames) m_refAt = 0;
    }
    m_refPlace = double(m_refAt) / double(frames);
}

void AudioEngine::allNotesOff() {
    m_machines.push({ MachineEvent::Silence });
    for (auto& [id, rt] : m_instruments) {
        rt->notes.reset();
        if (rt->inst) rt->inst->allNotesOff();
        if (rt->plugin) rt->plugin->allNotesOff();
    }
    m_sounding.clear();
}

void AudioEngine::silence() {
    allNotesOff();
    for (auto& [id, rt] : m_instruments) if (rt->plugin) rt->plugin->reset();
    for (auto& [id, rt] : m_effects) if (rt->plugin) rt->plugin->reset();
}

void AudioEngine::resetAllState() {
    allNotesOff();
    for (auto& [id, rt] : m_instruments) if (rt->plugin && rt->native) rt->plugin->reset();     // no end of an earlier note, and the same draws
    for (auto& [id, rt] : m_effects) {
        if (rt->plugin && rt->native) rt->plugin->reset();
        rt->part.reset();
        rt->trim = -1.f;
    }
    // What the effects that listen to another track would hear at first
    for (auto& slot : m_slotOut) for (auto& side : slot) std::fill(side.begin(), side.end(), 0.f);
    for (auto& slot : m_history) for (auto& side : slot) std::fill(side.begin(), side.end(), 0.f);
    for (auto* kept : { &m_taps, &m_waiting }) for (auto& [id, sound] : *kept) for (auto& side : sound) std::fill(side.begin(), side.end(), 0.f);
    m_vibrato = 0;
}

// ---------------------------------------------------------------------------
// Offline export: the whole song, from bar 1 to the end of the last clip, or the loop section
// ---------------------------------------------------------------------------
static void setLevel(std::vector<float>& L, std::vector<float>& R, float sampleRate, const AudioEngine::ExportOptions& opt, AudioEngine::ExportReport& report) {
    constexpr float kHighest = -1.f;    // dBTP: room for what MP3 and streaming encoders add
    Loudness meter;
    meter.prepare(sampleRate);
    meter.process(L.data(), R.data(), int(L.size()));
    report.lufs = meter.integrated();
    report.truePeak = meter.truePeak();
    using Level = AudioEngine::ExportOptions::Level;
    if (opt.level == Level::AsMixed || report.truePeak <= Loudness::SILENCE) return;
    float gain = kHighest - report.truePeak;
    if (opt.level == Level::Loudness) {
        if (report.lufs <= Loudness::SILENCE) return;
        report.heldByPeaks = opt.lufs - report.lufs > gain + 0.05f;
        gain = std::min(gain, opt.lufs - report.lufs);
    }
    const float g = dbToGain(gain);
    for (float& x : L) x *= g;
    for (float& x : R) x *= g;
    report.gain = gain;
    report.lufs += gain;
    report.truePeak += gain;
}

// The formats that are asked for. Compressed ones come from plugins (Plugins/Tools/HalfstarMp3)
bool AudioEngine::writeSong(const ExportOptions& opt, const std::vector<float>& L, const std::vector<float>& R, const QString& suffix, QString* error) const {
    const auto encode = [&](const QString& format, const QString& path, int quality) {
        if (path.isEmpty()) return true;
        const auto* enc = Extensions::get().encoder(format);
        if (!enc) {
            const QString name = format.toUpper();
            if (error) *error = QStringLiteral("%1 export needs the \"%1 Export\" plugin (Tools › Plugins).").arg(name);
            return false;
        }
        return enc->encode(ExportOptions::beside(path, suffix), L.data(), R.data(), L.size(), int(m_sr), quality, error);
    };
    if (!opt.wavPath.isEmpty() && !SampleCache::writeWav(ExportOptions::beside(opt.wavPath, suffix), L.data(), R.data(), int(L.size()), int(m_sr), opt.bits, error)) return false;
    return encode(QStringLiteral("flac"), opt.flacPath, opt.flacBits) && encode(QStringLiteral("mp3"), opt.mp3Path, opt.mp3Kbps);
}

// "Song.mp3" and " (tagged)": "Song (tagged).mp3"
QString AudioEngine::ExportOptions::beside(const QString& path, const QString& suffix) {
    if (suffix.isEmpty()) return path;
    const QFileInfo f(path);
    return f.dir().filePath(f.completeBaseName() + suffix + QLatin1Char('.') + f.suffix());
}

bool AudioEngine::exportSong(const ExportOptions& opt, std::function<bool(double)> progress, QString* error, ExportReport* report) {
    using Part = ExportOptions::Part;
    if (m_project.structureVersion != m_syncedVersion) syncRuntime();
    if (m_playing) stop();
    m_offline = true;

    double startTick = 0, totalTicks;
    int slotCount;
    const bool seamless = opt.part == Part::SeamlessSection;
    {
        auto g = m_project.lock();
        totalTicks = m_project.songLengthTicks();
        if (opt.part != Part::Song) {
            const bool range = opt.part == Part::Range;
            startTick = range ? opt.from : m_project.loopStart;
            totalTicks = range ? std::max(1, opt.to - opt.from) : std::max(m_project.meter.barTicks(), m_project.loopEnd - m_project.loopStart);
        } else if (totalTicks <= 0) {
            totalTicks = std::max(m_project.meter.barTicks(), m_project.loopEnd);
        }
        slotCount = std::min(int(m_project.tracks.size()) + 1, MAX_TRACKS);
        resetAllState();
        m_gains.fill({});
        for (auto& [id, rt] : m_frozen) { rt.next = -1; rt.l = rt.r = rt.restL = rt.restR = 0; }
        m_exporting = true;
        m_exportingLoop = seamless;
        m_pass = 0;     // the same draw for every export of a song
        m_loops = 0;
        m_since = m_position = startTick;
        m_looped = false;
        m_playing = true;
    }
    const long long musicFrames = std::llround(m_project.tempoMap().secondsBetween(startTick, startTick + totalTicks) * m_sr);
    const long long totalFrames = musicFrames + (seamless ? 0 : (long long)(opt.tailSeconds * m_sr));
    // A seamless loop is played twice, and the second time is kept: what rings after its end is
    // heard at its beginning, as when it repeats
    const long long before = seamless ? musicFrames : 0;

    std::vector<float> outL, outR;
    outL.reserve(size_t(before + totalFrames)); outR.reserve(size_t(before + totalFrames));
    std::vector<std::vector<float>> stems;
    if (!opt.stemsDir.isEmpty()) stems.resize(size_t(slotCount) * 2);

    if (opt.measures) {
        opt.measures->assign(size_t(slotCount), {});
        for (TrackMeasure& t : *opt.measures) t.prepare(float(m_sr));
    }
    bool cancelled = false;
    long long done = 0, late = 0;   // late: what the plugins add before the first sample, left out below
    while (done < before + totalFrames + late) {
        const int n = int(std::min<long long>(1024, before + totalFrames + late - done));
        {
            auto g = m_project.lock();
            if (!seamless && done >= musicFrames && m_playing) {
                // End of the song: let the tails ring out (reverb, delay, releases)
                m_playing = false;
                for (auto& [id, rt] : m_instruments) {
                    if (rt->notes.active()) { rt->notes.releaseKeys(); continue; }     // its echoes ring too
                    if (rt->inst) rt->inst->allNotesOff();
                    if (rt->plugin) rt->plugin->allNotesOff();
                }
                m_sounding.clear();
            }
            m_stemCapture = stems.empty() ? nullptr : &stems;
            m_measures = opt.measures;
            m_captureTrack = opt.track;
            m_onlyClip = opt.onlyClip;
            m_captureL = opt.trackL;
            m_captureR = opt.trackR;
            m_capturePlayed = opt.played;
            renderBlock(m_tmpL.data(), m_tmpR.data(), n, false);
            m_stemCapture = nullptr;
            m_measures = nullptr;
            m_captureL = m_captureR = nullptr;
            m_capturePlayed = nullptr;
            m_onlyClip = 0;
            late = m_routing.departure(0);
        }
        if (opt.measures) {         // nothing is kept: a long song would fill the memory
            (*opt.measures)[0].process(m_tmpL.data(), m_tmpR.data(), n);
            done += n;
            if (progress && (done % (1024 * 32) < 1024) && !progress(double(done) / double(before + totalFrames + late))) { cancelled = true; break; }
            continue;
        }
        outL.insert(outL.end(), m_tmpL.begin(), m_tmpL.begin() + n);
        outR.insert(outR.end(), m_tmpR.begin(), m_tmpR.begin() + n);
        done += n;
        if (progress && (done % (1024 * 32) < 1024) && !progress(double(done) / double(before + totalFrames + late))) { cancelled = true; break; }
    }

    {
        auto g = m_project.lock();
        m_playing = false;
        m_exporting = false;
        m_exportingLoop = false;
        automation::release(m_project);
        m_position = m_project.looping ? double(m_project.loopStart) : 0.0;
        resetAllState();
    }
    m_offline = false;
    if (cancelled) { if (error) *error = QStringLiteral("Export cancelled."); return false; }

    if (opt.measures) return true;
    const auto onTime = [&](std::vector<float>& v, long long delay) {
        const long long skipped = std::min<long long>(before + delay, (long long)v.size());
        if (skipped >= 0) v.erase(v.begin(), v.begin() + std::ptrdiff_t(skipped));
        else v.insert(v.begin(), size_t(-skipped), 0.f);        // a track that is wanted later
        v.resize(size_t(totalFrames), 0.f);
    };
    onTime(outL, late);
    onTime(outR, late);
    if (opt.trackL && opt.trackR) {
        auto g = m_project.lock();
        const int delay = m_routing.passed(std::max(0, slotOf(opt.track)));
        onTime(*opt.trackL, delay);
        onTime(*opt.trackR, delay);
        return true;
    }
    for (size_t s = 2; s < stems.size(); ++s) if (!stems[s].empty()) onTime(stems[s], m_routing.departure(int(s / 2)));
    ExportReport own;
    setLevel(outL, outR, m_sr, opt, report ? *report : own);

    if (!writeSong(opt, outL, outR, QString(), error)) return false;

    if (!opt.stemsDir.isEmpty()) {
        QDir().mkpath(opt.stemsDir);
        auto g = m_project.lock();
        for (int s = 1; s < slotCount; ++s) {
            if (m_routing.output(s) < 0) continue;      // drives sidechains, is not a part of the song
            auto& sl = stems[size_t(s) * 2];
            auto& sr = stems[size_t(s) * 2 + 1];
            float pk = 0;
            for (size_t i = 0; i < sl.size(); ++i) pk = std::max(pk, std::max(std::abs(sl[i]), std::abs(sr[i])));
            if (pk < 1e-5f) continue; // silent track
            QString name = m_project.tracks[size_t(s - 1)].name;
            name.replace(QRegularExpression(QStringLiteral("[^\\w\\- ]")), "_");
            const QString path = QDir(opt.stemsDir).filePath(QStringLiteral("%1 - %2.wav").arg(s, 2, 10, QChar('0')).arg(name));
            if (!SampleCache::writeWav(path, sl.data(), sr.data(), int(sl.size()), int(m_sr), pk > 1.f ? 32 : opt.bits, error)) return false;    // above 0 dB, only this format cuts nothing
        }
    }

    if (opt.voiceTag.isEmpty()) return true;
    const SamplePtr tag = SampleCache::instance().get(opt.voiceTag, error);
    if (!tag) return false;
    std::vector<long long> at { 0 };
    {
        auto g = m_project.lock();
        const TempoMap& map = m_project.tempoMap();
        const double step = double(opt.tagEvery) * m_project.meter.barTicks();
        for (double t = step; step > 0 && t < totalTicks; t += step) at.push_back(std::llround(map.secondsBetween(startTick, startTick + t) * m_sr));
    }
    voicetag::say(outL, outR, int(m_sr), *tag, at);
    return writeSong(opt, outL, outR, QStringLiteral(" (tagged)"), error);
}

} // namespace halfstar
