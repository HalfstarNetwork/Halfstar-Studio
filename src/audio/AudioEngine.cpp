#include "AudioEngine.h"
#include "core/PluginManager.h"
#include <limits>

#include "miniaudio.h"

#include <QDateTime>
#include <QSettings>
#include <QDir>
#include <QRegularExpression>
#include <QStandardPaths>
#include <cmath>
#include <cstring>

#ifdef HALFSTAR_HAS_MP3
#include <lame.h>
#include <QFile>
#endif

namespace halfstar {

using namespace dsp;

std::atomic<int> g_currentPatternId { 0 };

static void maPlaybackCallback(ma_device* dev, void* out, const void*, ma_uint32 frames) {
    static_cast<AudioEngine*>(dev->pUserData)->audioCallback(static_cast<float*>(out), int(frames));
}

static void maCaptureCallback(ma_device* dev, void*, const void* in, ma_uint32 frames) {
    static_cast<AudioEngine*>(dev->pUserData)->captureCallback(static_cast<const float*>(in), int(frames));
}

AudioEngine::AudioEngine(Project& project, QObject* parent) : QObject(parent), m_project(project) {
    m_tracks.resize(MAX_TRACKS);
    m_trackOut.resize(MAX_TRACKS);
    for (auto& t : m_tracks) for (auto& b : t) b.assign(MAX_BLOCK, 0.f);
    for (auto& t : m_trackOut) for (auto& b : t) b.assign(MAX_BLOCK, 0.f);
    m_tmpL.assign(MAX_BLOCK, 0.f);
    m_tmpR.assign(MAX_BLOCK, 0.f);
    for (auto& p : m_peaks) { p[0] = 0; p[1] = 0; }
}

AudioEngine::~AudioEngine() { shutdown(); }

bool AudioEngine::start(QString* error) {
    if (m_device) return true;
    // Output only. Full-duplex devices are avoided on purpose: opening output and
    // microphone together crashes inside WASAPI on some machines (e.g. no mic).
    // The microphone gets its own device, opened only when recording is armed.
    QSettings settings;
    const QString wanted = settings.value("audio/device").toString();
    m_bufferSize = std::clamp(settings.value("audio/buffer", 256).toInt(), 64, 4096);
    const ma_uint32 rate = ma_uint32(settings.value("audio/rate", 48000).toInt());

    // Look up the chosen output device by name (empty = system default)
    ma_context ctx;
    bool haveCtx = !wanted.isEmpty() && ma_context_init(nullptr, 0, nullptr, &ctx) == MA_SUCCESS;
    ma_device_id chosenId {};
    bool haveId = false;
    if (haveCtx) {
        ma_device_info* infos = nullptr;
        ma_uint32 count = 0;
        if (ma_context_get_devices(&ctx, &infos, &count, nullptr, nullptr) == MA_SUCCESS)
            for (ma_uint32 i = 0; i < count; ++i)
                if (QString::fromUtf8(infos[i].name) == wanted) { chosenId = infos[i].id; haveId = true; break; }
    }

    m_device = new ma_device;
    ma_device_config cfg = ma_device_config_init(ma_device_type_playback);
    cfg.playback.format = ma_format_f32;
    cfg.playback.channels = 2;
    cfg.playback.pDeviceID = haveId ? &chosenId : nullptr;
    cfg.sampleRate = rate;
    cfg.periodSizeInFrames = ma_uint32(m_bufferSize);
    cfg.dataCallback = maPlaybackCallback;
    cfg.pUserData = this;
    cfg.performanceProfile = ma_performance_profile_low_latency;
    if (ma_device_init(nullptr, &cfg, m_device) == MA_SUCCESS) {
        m_sr = float(m_device->sampleRate);
        m_deviceName = QString::fromUtf8(m_device->playback.name);
        SampleCache::instance().setSampleRate(m_sr);
        m_syncedVersion = 0;
        syncRuntime();
        if (haveCtx) ma_context_uninit(&ctx);
        if (ma_device_start(m_device) == MA_SUCCESS) return true;
        ma_device_uninit(m_device);
    } else if (haveCtx) {
        ma_context_uninit(&ctx);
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
    cfg.capture.format = ma_format_f32;
    cfg.capture.channels = 2;
    cfg.sampleRate = ma_uint32(m_sr);
    cfg.periodSizeInFrames = 256;
    cfg.dataCallback = maCaptureCallback;
    cfg.pUserData = this;
    if (ma_device_init(nullptr, &cfg, m_captureDevice) == MA_SUCCESS) {
        if (ma_device_start(m_captureDevice) == MA_SUCCESS) return true;
        ma_device_uninit(m_captureDevice);
    }
    delete m_captureDevice;
    m_captureDevice = nullptr;
    return false;
}

void AudioEngine::closeCapture() {
    if (!m_captureDevice) return;
    ma_device_uninit(m_captureDevice);
    delete m_captureDevice;
    m_captureDevice = nullptr;
    m_inputPeak = 0.f;
}

QStringList AudioEngine::outputDevices() {
    QStringList list;
    ma_context ctx;
    if (ma_context_init(nullptr, 0, nullptr, &ctx) != MA_SUCCESS) return list;
    ma_device_info* infos = nullptr;
    ma_uint32 count = 0;
    if (ma_context_get_devices(&ctx, &infos, &count, nullptr, nullptr) == MA_SUCCESS)
        for (ma_uint32 i = 0; i < count; ++i) list << QString::fromUtf8(infos[i].name);
    ma_context_uninit(&ctx);
    return list;
}

bool AudioEngine::restart(QString* error) {
    const bool wasPlaying = isPlaying();
    if (wasPlaying) stop();
    shutdown();
    return start(error);
}

void AudioEngine::prepareOffline(float sampleRate) {
    m_sr = sampleRate;
    SampleCache::instance().setSampleRate(m_sr);
    m_syncedVersion = 0;
    syncRuntime();
}

void AudioEngine::shutdown() {
    closeCapture();
    if (!m_device) return;
    ma_device_uninit(m_device);
    delete m_device;
    m_device = nullptr;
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
void AudioEngine::play() {
    if (m_playing) return;
    auto g = m_project.lock();
    if (m_recordArmed && m_captureDevice) {
        std::lock_guard r(m_recMutex);
        m_recL.clear(); m_recR.clear();
        m_recL.reserve(size_t(m_sr * 60)); m_recR.reserve(size_t(m_sr * 60));
        m_recordStartTick = m_position.load();
        m_recording = true;
    }
    m_playing = true;
    emit transportChanged();
}

void AudioEngine::stop() {
    {
        auto g = m_project.lock();
        bool wasPlaying = m_playing.exchange(false);
        for (auto& [id, rt] : m_channels) {
            if (rt->inst) rt->inst->allNotesOff();
            if (rt->plugin) rt->plugin->allNotesOff();
        }
        m_pendingOffs.clear();
        if (!wasPlaying) m_position = m_project.songMode ? double(m_project.loopStart) : 0.0; // second stop = back to start
    }
    if (m_recording.exchange(false)) finishRecording();
    emit transportChanged();
}

void AudioEngine::setPosition(double ticks) {
    auto g = m_project.lock();
    m_position = std::max(0.0, ticks);
    for (auto& [id, rt] : m_channels) if (rt->inst) rt->inst->allNotesOff();
    emit transportChanged();
}

void AudioEngine::setRecordArmed(bool on, int lane) {
    m_recordArmed = on;
    m_recordLane = lane;
    if (on) openCapture();
    else if (!m_recording) closeCapture();
}

void AudioEngine::finishRecording() {
    std::vector<float> L, R;
    {
        std::lock_guard r(m_recMutex);
        L.swap(m_recL); R.swap(m_recR);
    }
    if (L.size() < size_t(m_sr * 0.2f)) return;
    const QString path = recordingsDir() + "/" +
        QStringLiteral("Vocal %1.wav").arg(QDateTime::currentDateTime().toString("yyyy-MM-dd HH-mm-ss"));
    if (!SampleCache::writeWav(path, L.data(), R.data(), int(L.size()), int(m_sr), 24)) return;
    int clipId = 0;
    {
        auto g = m_project.lock();
        Clip c;
        c.id = clipId = m_project.newId();
        c.type = ClipType::Audio;
        c.lane = std::clamp(m_recordLane, 0, int(m_project.lanes.size()) - 1);
        c.start = int(m_recordStartTick);
        double seconds = L.size() / double(m_sr);
        c.length = std::max(1, int(seconds * m_project.bpm / 60.0 * PPQ));
        c.audioPath = path;
        c.tempoSync = false;
        c.sourceBpm = m_project.bpm;
        m_project.clips.push_back(c);
    }
    syncRuntime();
    emit recordingFinished(clipId);
}

// ---------------------------------------------------------------------------
// Live playing / preview
// ---------------------------------------------------------------------------
void AudioEngine::liveNote(int channelId, int key, float velocity, bool on) {
    std::lock_guard g(m_liveMutex);
    m_live.push_back({ channelId, key, velocity, on });
}

void AudioEngine::allLiveNotesOff() {
    auto g = m_project.lock();
    for (auto& [id, rt] : m_channels) if (rt->inst && !m_playing) rt->inst->allNotesOff();
}

void AudioEngine::previewSample(const QString& path) {
    SamplePtr s = SampleCache::instance().get(path);
    auto g = m_project.lock();
    m_preview = s;
    m_previewPos = 0;
}

void AudioEngine::stopPreview() {
    auto g = m_project.lock();
    m_preview.reset();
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

// ---------------------------------------------------------------------------
// Sync runtime objects with the project (main thread)
// ---------------------------------------------------------------------------
void AudioEngine::syncRuntime() {
    // 1) Work outside the lock: load samples and stretch clips
    struct Load { int id; QString path; SamplePtr s; };
    std::vector<Load> loads;
    struct ClipPrep { int id; QString path; double ratio; float pitch; SamplePtr s; };
    std::vector<ClipPrep> clipPreps;
    struct PlugReq { bool channel; int id; QString path; QByteArray state; bool instrument; bool native; std::unique_ptr<PluginInstance> inst; };
    auto& plugins = PluginManager::instance();
    // Native plugins (Plugins/Instruments, Plugins/Effects) are located by the feature they provide
    auto nativePath = [&plugins](const QString& feature) { return plugins.nativeBundle(feature); };
    std::vector<PlugReq> plugReqs;
    {
        auto g = m_project.lock();
        for (auto& c : m_project.channels) {
            if (c.type == InstrumentType::Sampler) {
                auto it = m_channels.find(c.id);
                if (it == m_channels.end() || it->second->samplePath != c.samplePath || it->second->type != c.type)
                    loads.push_back({ c.id, c.samplePath, nullptr });
            }
            if (c.type == InstrumentType::Vst3 && !c.pluginPath.isEmpty()) {
                auto it = m_channels.find(c.id);
                if (it == m_channels.end() || it->second->pluginPath != c.pluginPath || !it->second->plugin)
                    plugReqs.push_back({ true, c.id, c.pluginPath, c.pluginState, true, false, nullptr });
            }
            if (isNative(c.type)) {
                const QString path = nativePath(nativeProvides(c.type));
                auto it = m_channels.find(c.id);
                if (path.isEmpty()) m_lastError = QStringLiteral("The %1 plugin is missing or disabled (Plugins window).").arg(instrumentName(c.type));
                else if (it == m_channels.end() || it->second->type != c.type || it->second->pluginPath != path || !it->second->plugin)
                    plugReqs.push_back({ true, c.id, path, {}, true, true, nullptr });
            }
        }
        for (auto& t : m_project.mixer)
            for (auto& e : t.effects)
                if (e.type == EffectType::Vst3 && !e.pluginPath.isEmpty()) {
                    auto it = m_effects.find(e.uid);
                    if (it == m_effects.end() || it->second->pluginPath != e.pluginPath || !it->second->plugin)
                        plugReqs.push_back({ false, e.uid, e.pluginPath, e.pluginState, false, false, nullptr });
                } else if (e.type != EffectType::Vst3) {
                    const QString path = nativePath(nativeProvides(e.type));
                    auto it = m_effects.find(e.uid);
                    if (path.isEmpty()) m_lastError = QStringLiteral("The %1 plugin is missing or disabled (Plugins window).").arg(effectName(e.type));
                    else if (it == m_effects.end() || it->second->type != e.type || it->second->pluginPath != path || !it->second->plugin)
                        plugReqs.push_back({ false, e.uid, path, {}, false, true, nullptr });
                }
        for (auto& c : m_project.clips) {
            if (c.type != ClipType::Audio) continue;
            double ratio = 1.0;
            if (c.tempoSync && c.sourceBpm > 1) ratio = c.sourceBpm / m_project.bpm;
            clipPreps.push_back({ c.id, c.audioPath, ratio, c.pitch, nullptr });
        }
    }
    for (auto& l : loads) l.s = SampleCache::instance().get(l.path);
    for (auto& c : clipPreps) c.s = SampleCache::instance().stretched(c.path, c.ratio, c.pitch);
    for (auto& r : plugReqs) {
        QString err;
        r.inst = PluginHost::load(r.path, r.instrument, m_sr, MAX_BLOCK, &err);
        if (r.inst && !r.state.isEmpty()) r.inst->loadState(r.state);
        if (!r.inst) m_lastError = err;
    }

    // 2) Update under the lock
    auto g = m_project.lock();
    std::map<int, bool> seen;
    for (auto& c : m_project.channels) {
        seen[c.id] = true;
        auto& slot = m_channels[c.id];
        if (!slot || slot->type != c.type) {
            slot = std::make_unique<ChannelRT>();
            slot->type = c.type;
            slot->inst = createInstrument(c.type);
            if (slot->inst) slot->inst->prepare(m_sr);
            slot->bufL.assign(MAX_BLOCK, 0.f);
            slot->bufR.assign(MAX_BLOCK, 0.f);
        }
    }
    for (auto it = m_channels.begin(); it != m_channels.end();)
        it = seen.count(it->first) ? std::next(it) : m_channels.erase(it);
    for (auto& l : loads) {
        auto it = m_channels.find(l.id);
        if (it == m_channels.end()) continue;
        it->second->samplePath = l.path;
        if (auto* s = dynamic_cast<SamplerInstrument*>(it->second->inst.get())) s->setSample(l.s);
    }

    std::map<int, bool> seenFx;
    for (auto& t : m_project.mixer)
        for (auto& e : t.effects) {
            seenFx[e.uid] = true;
            auto& slot = m_effects[e.uid];
            if (!slot || slot->type != e.type) {
                slot = std::make_unique<EffectRT>();
                slot->type = e.type;
            }
        }
    for (auto it = m_effects.begin(); it != m_effects.end();)
        it = seenFx.count(it->first) ? std::next(it) : m_effects.erase(it);

    for (auto& r : plugReqs) {
        if (r.channel) {
            auto it = m_channels.find(r.id);
            if (it != m_channels.end()) {
                it->second->plugin = std::move(r.inst);
                it->second->pluginPath = r.path;
                it->second->native = r.native;
                it->second->sent.clear();
            }
        } else {
            auto it = m_effects.find(r.id);
            if (it != m_effects.end()) {
                it->second->plugin = std::move(r.inst);
                it->second->pluginPath = r.path;
                it->second->native = r.native;
                it->second->sent.clear();
            }
        }
    }

    m_audioClips.clear();
    for (auto& c : clipPreps) if (c.s) m_audioClips[c.id] = c.s;
    m_syncedVersion = m_project.structureVersion;
}

PluginInstance* AudioEngine::channelPlugin(int channelId) {
    auto it = m_channels.find(channelId);
    return it != m_channels.end() ? it->second->plugin.get() : nullptr;
}

PluginInstance* AudioEngine::effectPlugin(int uid) {
    auto it = m_effects.find(uid);
    return it != m_effects.end() ? it->second->plugin.get() : nullptr;
}

void AudioEngine::storePluginStates() {
    auto g = m_project.lock();
    for (auto& c : m_project.channels)
        if (auto* p = channelPlugin(c.id)) c.pluginState = p->saveState();
    for (auto& t : m_project.mixer)
        for (auto& e : t.effects)
            if (auto* p = effectPlugin(e.uid)) e.pluginState = p->saveState();
}

float AudioEngine::trackPeak(int track, int side) const {
    if (track < 0 || track >= MAX_TRACKS) return 0.f;
    return m_peaks[size_t(track)][size_t(side & 1)].load();
}

float AudioEngine::effectReduction(int uid) const {
    auto it = m_effects.find(uid);
    return it != m_effects.end() ? it->second->reduction.load() : 0.f;
}

// ---------------------------------------------------------------------------
// Rendering
// ---------------------------------------------------------------------------
void AudioEngine::captureCallback(const float* in, int frames) {
    if (!in) return;
    float pk = 0;
    for (int i = 0; i < frames * 2; ++i) pk = std::max(pk, std::abs(in[i]));
    m_inputPeak = std::max(pk, m_inputPeak.load() * 0.9f);
    if (!m_recording) return;
    std::lock_guard r(m_recMutex);
    for (int i = 0; i < frames; ++i) { m_recL.push_back(in[i * 2]); m_recR.push_back(in[i * 2 + 1]); }
}

void AudioEngine::audioCallback(float* out, int frames) {
    std::memset(out, 0, sizeof(float) * size_t(frames) * 2);
    if (m_offline) return;
    auto g = m_project.lock();
    if (m_project.structureVersion != m_syncedVersion) {
        // Structure changed and syncRuntime() has not run yet: stay silent
        return;
    }
    int done = 0;
    while (done < frames) {
        int n = std::min(frames - done, MAX_BLOCK);
        renderBlock(m_tmpL.data(), m_tmpR.data(), n, true);
        for (int i = 0; i < n; ++i) {
            out[(done + i) * 2] = m_tmpL[size_t(i)];
            out[(done + i) * 2 + 1] = m_tmpR[size_t(i)];
        }
        done += n;
    }
}

double AudioEngine::loopLength() const {
    if (!m_project.songMode) {
        for (auto& p : m_project.patterns)
            if (p.id == g_currentPatternId) return p.lengthTicks();
        return m_project.patterns.empty() ? TICKS_PER_BAR : m_project.patterns.front().lengthTicks();
    }
    if (m_project.loopEnd > m_project.loopStart) return m_project.loopEnd;
    return std::max(TICKS_PER_BAR, m_project.songLengthTicks());
}

void AudioEngine::renderBlock(float* outL, float* outR, int n, bool realtime) {
    m_outL = outL; m_outR = outR; m_outPos = 0;
    int done = 0;
    while (done < n) {
        int m = std::min(SUB_BLOCK, n - done);
        renderSub(m, realtime);
        done += m;
    }
}

void AudioEngine::renderSub(int n, bool realtime) {
    const double tps = m_project.bpm * PPQ / (60.0 * m_sr); // ticks per sample
    for (auto& [id, rt] : m_channels) rt->events.clear();

    // Live events
    if (realtime) {
        std::lock_guard g(m_liveMutex);
        for (auto& e : m_live) {
            auto it = m_channels.find(e.channel);
            if (it == m_channels.end()) continue;
            it->second->events.push_back({ 0, e.on, e.key, e.vel, false, -1000 - e.key });
        }
        m_live.clear();
    }

    double t0 = m_position.load();
    if (m_playing) {
        double end = loopLength();
        double start = m_project.songMode ? double(m_project.loopEnd > m_project.loopStart ? m_project.loopStart : 0) : 0.0;
        if (t0 >= end) t0 = start;
        double t1 = t0 + n * tps;
        if (t1 > end) {
            // Loop wraps inside this block
            int split = std::clamp(int((end - t0) / tps), 0, n);
            collectEvents(t0, end, split, tps);
            // shift events of the second part
            std::vector<std::pair<int, size_t>> firstCounts;
            for (auto& [id, rt] : m_channels) firstCounts.push_back({ id, rt->events.size() });
            // notes cut at the loop point
            for (auto& off : m_pendingOffs) {
                auto it = m_channels.find(off.channel);
                if (it != m_channels.end()) it->second->events.push_back({ split, false, off.key, 0, false, off.tag });
            }
            m_pendingOffs.clear();
            double t1b = start + (n - split) * tps;
            std::map<int, std::vector<NoteEvent>> saved;
            for (auto& [id, rt] : m_channels) { saved[id] = std::move(rt->events); rt->events.clear(); }
            collectEvents(start, t1b, n - split, tps);
            for (auto& [id, rt] : m_channels) {
                for (auto& e : rt->events) e.offset += split;
                auto& s = saved[id];
                s.insert(s.end(), rt->events.begin(), rt->events.end());
                rt->events = std::move(s);
            }
            if (m_project.songMode) applyAutomation(start);
            renderAudioClips(t0, split, tps);
            m_position = t1b;
        } else {
            if (m_project.songMode) applyAutomation(t0);
            collectEvents(t0, t1, n, tps);
            m_position = t1;
        }
    }

    // Clear the buses
    const int nt = std::min(int(m_project.mixer.size()), MAX_TRACKS);
    for (int t = 0; t < nt; ++t) {
        std::fill_n(m_tracks[size_t(t)][0].begin(), n, 0.f);
        std::fill_n(m_tracks[size_t(t)][1].begin(), n, 0.f);
    }

    // Audio clips
    if (m_playing && m_project.songMode) renderAudioClips(t0, n, tps);

    // Instruments
    TransportInfo ti { m_project.bpm, t0 / PPQ, m_playing.load() };
    for (auto& c : m_project.channels) {
        auto it = m_channels.find(c.id);
        if (it == m_channels.end()) continue;
        ChannelRT& rt = *it->second;
        auto& ev = rt.events;
        std::stable_sort(ev.begin(), ev.end(), [](const NoteEvent& a, const NoteEvent& b) {
            return a.offset < b.offset || (a.offset == b.offset && !a.on && b.on);
        });
        float* L = rt.bufL.data();
        float* R = rt.bufR.data();
        std::fill_n(L, n, 0.f);
        std::fill_n(R, n, 0.f);
        if (rt.inst) {
            if (ev.empty() && rt.inst->isSilent()) continue;
            rt.inst->process(L, R, n, ev, c);
        } else if (rt.plugin) {
            if (rt.native) pushParams(*rt.plugin, rt.sent, c.params, instrumentParams(c.type));
            rt.plugin->process(L, R, n, ev, ti);
        } else continue;
        if (c.muted) continue;
        float g = faderGain(c.volume), pl, pr;
        panGains(c.pan, pl, pr);
        int t = std::clamp(c.mixerTrack, 0, nt - 1);
        float* dl = m_tracks[size_t(t)][0].data();
        float* dr = m_tracks[size_t(t)][1].data();
        for (int i = 0; i < n; ++i) { dl[i] += L[i] * g * pl; dr[i] += R[i] * g * pr; }
    }

    // Metronome
    if (m_metronome && m_playing && nt > 0) {
        float* dl = m_tracks[0][0].data();
        float* dr = m_tracks[0][1].data();
        for (int i = 0; i < n; ++i) {
            double tick = t0 + i * tps;
            double beatPos = std::fmod(tick, double(PPQ));
            if (beatPos < tps) {
                m_metroEnv = 1.0;
                m_metroFreq = std::fmod(tick, double(TICKS_PER_BAR)) < tps ? 1600.0 : 1000.0;
            }
            if (m_metroEnv > 1e-3) {
                m_metroPhase += m_metroFreq / m_sr;
                float s = float(std::sin(m_metroPhase * TWO_PI) * m_metroEnv * 0.25);
                dl[i] += s; dr[i] += s;
                m_metroEnv *= 0.9985;
            }
        }
    }

    // Browser preview
    if (m_preview && nt > 0) {
        const Sample& s = *m_preview;
        float* dl = m_tracks[0][0].data();
        float* dr = m_tracks[0][1].data();
        for (int i = 0; i < n; ++i) {
            int idx = int(m_previewPos);
            if (idx >= s.frames()) { m_preview.reset(); break; }
            dl[i] += s.left[size_t(idx)] * 0.8f;
            dr[i] += s.right[size_t(idx)] * 0.8f;
            m_previewPos += 1;
        }
    }

    processMixer(n);
}

void AudioEngine::collectEvents(double t0, double t1, int n, double tps) {
    if (n <= 0 || t1 <= t0) return;
    if (!m_project.songMode) {
        for (auto& p : m_project.patterns)
            if (p.id == g_currentPatternId) {
                addPatternEvents(p, 0, p.lengthTicks(), 0, 0, t0, t1, n, tps);
                return;
            }
        if (!m_project.patterns.empty()) {
            auto& p = m_project.patterns.front();
            addPatternEvents(p, 0, p.lengthTicks(), 0, 0, t0, t1, n, tps);
        }
        return;
    }
    for (auto& c : m_project.clips) {
        if (c.type != ClipType::Pattern) continue;
        if (c.lane >= 0 && c.lane < int(m_project.lanes.size()) && m_project.lanes[size_t(c.lane)].muted) continue;
        if (c.start >= t1 || c.start + c.length <= t0) continue;
        for (auto& p : m_project.patterns)
            if (p.id == c.patternId) { addPatternEvents(p, c.start, c.start + c.length, c.offset, c.id, t0, t1, n, tps); break; }
    }
}

void AudioEngine::addPatternEvents(const Pattern& pat, int clipStart, int clipEnd, int clipOffset, int clipId,
                                   double t0, double t1, int n, double tps) {
    const int plen = std::max(1, pat.lengthTicks());
    // Pattern repetitions touched by the window [t0, t1)
    double localStart = t0 - clipStart + clipOffset;
    int firstRep = std::max(0, int(std::floor((localStart - plen) / plen)));
    int lastRep = int(std::floor((t1 - clipStart + clipOffset) / plen));
    const float swingTicks = pat.swing * TICKS_PER_STEP * 0.66f;
    for (auto& [chId, notes] : pat.notes) {
        auto it = m_channels.find(chId);
        if (it == m_channels.end()) continue;
        auto& ev = it->second->events;
        for (int rep = firstRep; rep <= lastRep; ++rep) {
            double repBase = double(clipStart) - clipOffset + double(rep) * plen;
            for (size_t ni = 0; ni < notes.size(); ++ni) {
                const Note& note = notes[ni];
                double nStart = repBase + note.start;
                if (swingTicks > 0 && note.start % (2 * TICKS_PER_STEP) == TICKS_PER_STEP) nStart += swingTicks;
                double nEnd = repBase + std::min(note.start + note.length, plen);
                if (nEnd <= t0 - 1 && nStart < t0) continue;
                if (nStart >= t1) continue;
                const int rolls = std::max(1, note.roll);
                const double sub = double(note.length) / rolls;
                for (int r = 0; r < rolls; ++r) {
                    double on = nStart + r * sub;
                    double off = on + (rolls > 1 ? sub * 0.85 : sub);
                    if (on < clipStart || on >= clipEnd) continue;
                    off = std::min(off, double(clipEnd));
                    int tag = int((uint32_t(clipId) * 2654435761u) ^ (uint32_t(rep) * 40503u) ^ (uint32_t(ni) << 8) ^ uint32_t(r) ^ (uint32_t(chId) << 20)) & 0x7fffffff;
                    float vel = note.velocity * (rolls > 1 ? (0.75f + 0.25f * float(r + 1) / rolls) : 1.f);
                    if (on >= t0 && on < t1)
                        ev.push_back({ std::clamp(int((on - t0) / tps), 0, std::max(0, n - 1)), true, note.key, vel, note.slide, tag });
                    if (off >= t0 && off < t1)
                        ev.push_back({ std::clamp(int((off - t0) / tps), 0, std::max(0, n - 1)), false, note.key, 0.f, false, tag });
                }
            }
        }
    }
}

void AudioEngine::applyAutomation(double tick) {
    for (auto& c : m_project.clips) {
        if (c.type != ClipType::Automation || c.points.empty()) continue;
        if (tick < c.start || tick >= c.start + c.length) continue;
        if (c.lane >= 0 && c.lane < int(m_project.lanes.size()) && m_project.lanes[size_t(c.lane)].muted) continue;
        double local = tick - c.start + c.offset;
        float v = c.points.front().value;
        for (size_t i = 0; i < c.points.size(); ++i) {
            const auto& p = c.points[i];
            if (local < p.tick) {
                if (i == 0) { v = p.value; break; }
                const auto& a = c.points[i - 1];
                float t = float((local - a.tick) / std::max(1, p.tick - a.tick));
                v = a.value + (p.value - a.value) * t;
                break;
            }
            v = p.value;
        }
        ParamRef ref = resolveParam(m_project, c.paramId);
        if (ref.valid()) ref.setNorm(v);
    }
}

void AudioEngine::renderAudioClips(double t0, int n, double tps) {
    const int nt = std::min(int(m_project.mixer.size()), MAX_TRACKS);
    const double samplesPerTick = 1.0 / tps;
    const int fade = int(m_sr * 0.003f);
    for (auto& c : m_project.clips) {
        if (c.type != ClipType::Audio) continue;
        if (c.lane < 0 || c.lane >= int(m_project.lanes.size())) continue;
        const Lane& lane = m_project.lanes[size_t(c.lane)];
        if (lane.muted) continue;
        double t1 = t0 + n * tps;
        if (c.start >= t1 || c.start + c.length <= t0) continue;
        auto it = m_audioClips.find(c.id);
        if (it == m_audioClips.end()) continue;
        const Sample& s = *it->second;
        int t = std::clamp(lane.mixerTrack, 0, nt - 1);
        float* dl = m_tracks[size_t(t)][0].data();
        float* dr = m_tracks[size_t(t)][1].data();
        const double clipLenSamples = c.length * samplesPerTick;
        for (int i = 0; i < n; ++i) {
            double tick = t0 + i * tps;
            if (tick < c.start || tick >= c.start + c.length) continue;
            double rel = (tick - c.start) * samplesPerTick;
            long long idx = (long long)((tick - c.start + c.offset) * samplesPerTick);
            if (idx < 0 || idx >= s.frames()) continue;
            float g = c.gain;
            if (rel < fade) g *= float(rel / fade);
            double remain = clipLenSamples - rel;
            if (remain < fade) g *= float(std::max(0.0, remain / fade));
            dl[i] += s.left[size_t(idx)] * g;
            dr[i] += s.right[size_t(idx)] * g;
        }
    }
}

void AudioEngine::processMixer(int n) {
    const int nt = std::min(int(m_project.mixer.size()), MAX_TRACKS);
    if (nt == 0) return;
    bool anySolo = false;
    for (int t = 1; t < nt; ++t) anySolo |= m_project.mixer[size_t(t)].solo;

    TransportInfo ti { m_project.bpm, m_position.load() / PPQ, m_playing.load() };
    std::vector<NoteEvent> noEvents;
    auto runEffects = [&](int t) {
        MixerTrack& tr = m_project.mixer[size_t(t)];
        float* L = m_tracks[size_t(t)][0].data();
        float* R = m_tracks[size_t(t)][1].data();
        for (auto& e : tr.effects) {
            if (e.bypass) continue;
            auto it = m_effects.find(e.uid);
            if (it == m_effects.end()) continue;
            EffectRT& rt = *it->second;
            if (!rt.plugin) continue;
            const float* sideL = nullptr;
            const float* sideR = nullptr;
            if (rt.native) {
                pushParams(*rt.plugin, rt.sent, e.params, effectParams(e.type));
                if (e.type == EffectType::Compressor) {
                    // Sidechain source: another mixer track (its output from the previous block)
                    const int src = int(e.params[CompP::Sidechain]);
                    if (src > 0 && src < nt && src != t) {
                        sideL = m_trackOut[size_t(src)][0].data();
                        sideR = m_trackOut[size_t(src)][1].data();
                    }
                }
            }
            rt.plugin->process(L, R, n, noEvents, ti, sideL, sideR);
            if (rt.native) rt.reduction = float(rt.plugin->outputValue(kMeterParamId) * 48.0);
        }
    };

    for (int t = 1; t < nt; ++t) {
        MixerTrack& tr = m_project.mixer[size_t(t)];
        runEffects(t);
        float g = faderGain(tr.volume), pl, pr;
        panGains(tr.pan, pl, pr);
        bool silent = tr.muted || (anySolo && !tr.solo);
        if (silent) g = 0;
        float* L = m_tracks[size_t(t)][0].data();
        float* R = m_tracks[size_t(t)][1].data();
        float* oL = m_trackOut[size_t(t)][0].data();
        float* oR = m_trackOut[size_t(t)][1].data();
        int dest = tr.output > t && tr.output < nt ? tr.output : 0;
        float* dl = m_tracks[size_t(dest)][0].data();
        float* dr = m_tracks[size_t(dest)][1].data();
        float pkL = 0, pkR = 0;
        for (int i = 0; i < n; ++i) {
            float l = L[i] * g * pl, r = R[i] * g * pr;
            oL[i] = l; oR[i] = r;
            dl[i] += l; dr[i] += r;
            pkL = std::max(pkL, std::abs(l));
            pkR = std::max(pkR, std::abs(r));
        }
        m_peaks[size_t(t)][0] = std::max(pkL, m_peaks[size_t(t)][0].load() * 0.92f);
        m_peaks[size_t(t)][1] = std::max(pkR, m_peaks[size_t(t)][1].load() * 0.92f);
        if (m_stemCapture && size_t(t) < m_stemCapture->size() / 2) {
            auto& sl = (*m_stemCapture)[size_t(t) * 2];
            auto& sr = (*m_stemCapture)[size_t(t) * 2 + 1];
            sl.insert(sl.end(), oL, oL + n);
            sr.insert(sr.end(), oR, oR + n);
        }
    }
    // Master
    runEffects(0);
    MixerTrack& m = m_project.mixer[0];
    float g = m.muted ? 0.f : faderGain(m.volume), pl, pr;
    panGains(m.pan, pl, pr);
    float* L = m_tracks[0][0].data();
    float* R = m_tracks[0][1].data();
    float pkL = 0, pkR = 0;
    for (int i = 0; i < n; ++i) {
        float l = L[i] * g * pl, r = R[i] * g * pr;
        if (!std::isfinite(l)) l = 0;
        if (!std::isfinite(r)) r = 0;
        m_outL[m_outPos + i] = l;
        m_outR[m_outPos + i] = r;
        pkL = std::max(pkL, std::abs(l));
        pkR = std::max(pkR, std::abs(r));
    }
    m_outPos += n;
    m_peaks[0][0] = std::max(pkL, m_peaks[0][0].load() * 0.92f);
    m_peaks[0][1] = std::max(pkR, m_peaks[0][1].load() * 0.92f);
}

void AudioEngine::resetAllState() {
    for (auto& [id, rt] : m_channels) {
        if (rt->inst) rt->inst->allNotesOff();
        if (rt->plugin) rt->plugin->allNotesOff();
    }
    for (auto& [id, rt] : m_effects) if (rt->plugin && rt->native) rt->plugin->reset();
    m_pendingOffs.clear();
}

// ---------------------------------------------------------------------------
// Offline export
// ---------------------------------------------------------------------------
bool AudioEngine::exportSong(const ExportOptions& opt, std::function<bool(double)> progress, QString* error) {
    if (m_project.structureVersion != m_syncedVersion) syncRuntime();
    bool wasPlaying = m_playing;
    if (wasPlaying) stop();
    m_offline = true;

    bool songModeBefore;
    double totalTicks;
    int nTracks;
    {
        auto g = m_project.lock();
        songModeBefore = m_project.songMode;
        if (m_project.clips.empty()) m_project.songMode = false;
        totalTicks = m_project.songMode ? double(m_project.songLengthTicks()) : loopLength();
        nTracks = std::min(int(m_project.mixer.size()), MAX_TRACKS);
        resetAllState();
        m_position = 0;
        m_playing = true;
    }
    const double tps = m_project.bpm * PPQ / (60.0 * m_sr);
    const long long musicFrames = (long long)(totalTicks / tps);
    const long long totalFrames = musicFrames + (long long)(opt.tailSeconds * m_sr);

    std::vector<float> outL, outR;
    outL.reserve(size_t(totalFrames)); outR.reserve(size_t(totalFrames));
    std::vector<std::vector<float>> stems;
    if (!opt.stemsDir.isEmpty()) stems.resize(size_t(nTracks) * 2);

    bool cancelled = false;
    long long done = 0;
    while (done < totalFrames) {
        int n = int(std::min<long long>(1024, totalFrames - done));
        {
            auto g = m_project.lock();
            if (done >= musicFrames && m_playing) {
                // end of song: let tails ring out (reverb, delay)
                m_playing = false;
                for (auto& [id, rt] : m_channels) if (rt->inst) rt->inst->allNotesOff();
            }
            m_stemCapture = stems.empty() ? nullptr : &stems;
            renderBlock(m_tmpL.data(), m_tmpR.data(), n, false);
            m_stemCapture = nullptr;
        }
        outL.insert(outL.end(), m_tmpL.begin(), m_tmpL.begin() + n);
        outR.insert(outR.end(), m_tmpR.begin(), m_tmpR.begin() + n);
        done += n;
        if (progress && (done % (1024 * 32) < 1024) && !progress(double(done) / totalFrames)) { cancelled = true; break; }
    }

    {
        auto g = m_project.lock();
        m_playing = false;
        m_position = 0;
        m_project.songMode = songModeBefore;
        resetAllState();
    }
    m_offline = false;
    if (cancelled) { if (error) *error = QStringLiteral("Export cancelled."); return false; }

    const int frames = int(outL.size());
    if (!opt.wavPath.isEmpty() && !SampleCache::writeWav(opt.wavPath, outL.data(), outR.data(), frames, int(m_sr), opt.bits, error))
        return false;

    if (!opt.stemsDir.isEmpty()) {
        QDir().mkpath(opt.stemsDir);
        auto g = m_project.lock();
        for (int t = 1; t < nTracks; ++t) {
            auto& sl = stems[size_t(t) * 2];
            auto& sr = stems[size_t(t) * 2 + 1];
            float pk = 0;
            for (size_t i = 0; i < sl.size(); ++i) pk = std::max(pk, std::max(std::abs(sl[i]), std::abs(sr[i])));
            if (pk < 1e-5f) continue; // silent track
            QString name = m_project.mixer[size_t(t)].name;
            name.replace(QRegularExpression(QStringLiteral("[^\\w\\- ]")), "_");
            QString path = QDir(opt.stemsDir).filePath(QStringLiteral("%1 - %2.wav").arg(t, 2, 10, QChar('0')).arg(name));
            if (!SampleCache::writeWav(path, sl.data(), sr.data(), int(sl.size()), int(m_sr), opt.bits, error)) return false;
        }
    }

    if (!opt.mp3Path.isEmpty()) {
#ifdef HALFSTAR_HAS_MP3
        lame_global_flags* gf = lame_init();
        lame_set_in_samplerate(gf, int(m_sr));
        lame_set_out_samplerate(gf, m_sr > 48000 ? 48000 : int(m_sr));
        lame_set_num_channels(gf, 2);
        lame_set_brate(gf, opt.mp3Kbps);
        lame_set_mode(gf, JOINT_STEREO);
        lame_set_quality(gf, 2);
        if (lame_init_params(gf) < 0) { lame_close(gf); if (error) *error = "Failed to initialize LAME."; return false; }
        QFile f(opt.mp3Path);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) { lame_close(gf); if (error) *error = f.errorString(); return false; }
        std::vector<unsigned char> mp3(size_t(1.25 * 8192 + 7200));
        for (int i = 0; i < frames; i += 8192) {
            int m = std::min(8192, frames - i);
            int bytes = lame_encode_buffer_ieee_float(gf, outL.data() + i, outR.data() + i, m, mp3.data(), int(mp3.size()));
            if (bytes > 0) f.write(reinterpret_cast<const char*>(mp3.data()), bytes);
        }
        int bytes = lame_encode_flush(gf, mp3.data(), int(mp3.size()));
        if (bytes > 0) f.write(reinterpret_cast<const char*>(mp3.data()), bytes);
        lame_close(gf);
#else
        if (error) *error = QStringLiteral("This build has no MP3 export.");
        return false;
#endif
    }
    return true;
}

} // namespace halfstar
