#include "OwnInstruments.h"
#include "App.h"
#include "Extensions.h"
#include "Pads.h"
#include "PluginManager.h"
#include "ProjectStore.h"
#include "audio/Sample.h"
#include "audio/SampleAnalysis.h"
#include "vst/PluginHost.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <algorithm>
#include <cmath>
#include <map>

namespace halfstar::own {

namespace {

constexpr int BLOCK = 256;
constexpr float QUIET = 1e-3f;          // -60 dB

float peakOf(const std::vector<float>& l, const std::vector<float>& r, size_t from, size_t to) {
    float m = 0;
    for (size_t i = from; i < std::min(to, l.size()); ++i) m = std::max({ m, std::abs(l[i]), std::abs(r[i]) });
    return m;
}

// The folder of a new instrument. Hidden while it is being made: what is seen is always complete
class Place {
public:
    explicit Place(const QString& name) {
        const QString safe = ProjectStore::sanitize(name);
        for (int i = 1; m_name.isEmpty(); ++i) {
            const QString n = i == 1 ? safe : QStringLiteral("%1 %2").arg(safe).arg(i);
            if (!QFileInfo::exists(folder() + QLatin1Char('/') + n) && !QFileInfo::exists(folder() + QStringLiteral("/.") + n)) m_name = n;
        }
        m_made = QDir().mkpath(path() + QStringLiteral("/Samples"));
    }
    ~Place() { if (m_made && !m_kept) QDir(path()).removeRecursively(); }
    bool made() const { return m_made; }
    QString path() const { return folder() + QStringLiteral("/.") + m_name; }
    // Writes the SFZ file and shows the folder. Returns the file; empty: see error
    QString finish(const QString& text, QString* error) {
        const QString file = QLatin1Char('/') + m_name + QStringLiteral(".sfz"), shown = folder() + QLatin1Char('/') + m_name;
        if (!writeText(path() + file, text, error)) return {};
        m_kept = QDir().rename(path(), shown);
        if (!m_kept && error) *error = QStringLiteral("The folder of the instrument could not be created.");
        return m_kept ? shown + file : QString();
    }
private:
    static bool writeText(const QString& path, const QString& text, QString* error);
    QString m_name;
    bool m_made = false, m_kept = false;
};

bool Place::writeText(const QString& path, const QString& text, QString* error) {
    QFile f(path);
    const QByteArray bytes = text.toUtf8();
    if (f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size() && f.flush()) return true;
    if (error) *error = f.errorString();
    return false;
}

QString number(double v) { return QString::number(v, 'f', 3); }

// The first and the last key that each recorded one plays: half way to its neighbours
std::pair<int, int> reach(const std::vector<int>& keys, size_t i) {
    return { i == 0 ? 0 : (keys[i - 1] + keys[i]) / 2 + 1, i + 1 == keys.size() ? 127 : (keys[i] + keys[i + 1]) / 2 };
}

struct Take {
    std::vector<float> l, r;
    int loopStart = 0;                  // 0: no loop
    float peak = 0;
};

class Recorder {
public:
    Recorder(PluginInstance& plugin, int sampleRate, double held) : m_plugin(plugin), m_sr(sampleRate), m_held(held) {}

    Take record(int key, int velocity) {
        Take t;
        const int hold = int(m_held * m_sr);
        m_plugin.reset();
        run(t, hold, true, key, velocity);
        // Does it hold? Voices that beat go up and down: when in doubt, listen for longer
        const bool over = peakOf(t.l, t.r, t.l.size() - size_t(0.4 * m_sr), t.l.size()) < 0.003f * peakOf(t.l, t.r, 0, t.l.size());
        bool holds = !over && slope(t, t.l.size() / 2) > FALLS;
        if (!holds && !over) {
            Take more = t;
            run(more, 4 * m_sr);
            holds = slope(more, t.l.size() / 2) > FALLS;
            if (!holds) t = std::move(more);
        }
        t.peak = peakOf(t.l, t.r, 0, t.l.size());
        if (holds) {
            t.loopStart = makeLoop(t.l, t.r, m_sr);
        } else {
            // It dies away by itself: until nothing is heard, or for as long as a long piano note
            const size_t most = size_t(14.0 * m_sr), part = size_t(0.4 * m_sr);
            const auto heard = [&] { return peakOf(t.l, t.r, t.l.size() - part, t.l.size()) > t.peak * QUIET; };
            while (t.l.size() < most && heard()) run(t, m_sr / 2);
            const bool cut = heard();
            size_t end = t.l.size();
            while (end > 1 && std::max(std::abs(t.l[end - 1]), std::abs(t.r[end - 1])) < t.peak * QUIET * 0.3f) --end;
            t.l.resize(end);
            t.r.resize(end);
            const size_t fade = std::min(end, size_t((cut ? 1.5 : 0.05) * m_sr));
            for (size_t k = 0; k < fade; ++k) { const float g = float(k) / float(fade); t.l[end - 1 - k] *= g; t.r[end - 1 - k] *= g; }
        }
        silence(key);
        return t;
    }

    // Seconds that a note takes to fall by 100 dB once its key is let go, as SFZ counts them. What it
    // loses by itself, as a bell does, is already in the recording. 0: letting go changes nothing
    double release(int key, int velocity, const Take& held) {
        Take t;
        m_plugin.reset();
        run(t, int(0.6 * m_sr), true, key, velocity);
        const size_t from = t.l.size(), step = size_t(0.02 * m_sr);
        process(t, BLOCK, { { 0, false, key, 0.f, false, 1 } });
        const float nothing = held.peak * 1e-4f;
        double six = 0, seconds = 0, fallen = 0;
        for (size_t at = from; at < from + size_t(8.0 * m_sr); at += step) {
            while (t.l.size() < at + step) run(t, BLOCK);
            // The same moment of the note that was held, inside its loop when it has one
            size_t same = at;
            if (held.loopStart > 0 && same + step > held.l.size()) same = size_t(held.loopStart) + (same - size_t(held.loopStart)) % (held.l.size() - size_t(held.loopStart) - step);
            const float before = energy(held, same, same + step), now = energy(t, at, at + step);
            if (before < nothing) break;        // over in any case
            const double fell = 20 * std::log10(double(before) / std::max(now, 1e-9f));
            const double when = double(at - from) / m_sr + 0.01;
            if (fell < 6) six = when;           // the first moment says little
            seconds = when;
            fallen = fell;
            if (fell > 40) break;
        }
        silence(key);
        if (fallen < 3) return held.loopStart > 0 ? 20 : 0;
        if (seconds <= six) return std::clamp(seconds * 100 / fallen, 0.02, 20.0);
        return std::clamp((seconds - six) * 100 / std::max(3.0, fallen - 6), 0.02, 20.0);
    }

private:
    PluginInstance& m_plugin;
    int m_sr;
    double m_held;

    static constexpr double FALLS = -0.7;       // dB in a second: less than this, a note holds

    // How the level moves from there to the end, in dB each second
    double slope(const Take& t, size_t from) const {
        const size_t part = size_t(m_sr / 20);
        double n = 0, x = 0, y = 0, xx = 0, xy = 0;
        for (size_t at = from; at + part <= t.l.size(); at += part) {
            const double time = double(at - from) / m_sr, level = 20 * std::log10(std::max(energy(t, at, at + part), 1e-6f));
            n += 1; x += time; y += level; xx += time * time; xy += time * level;
        }
        const double spread = n * xx - x * x;
        return spread > 0 ? (n * xy - x * y) / spread : 0;
    }
    static float energy(const Take& t, size_t from, size_t to) {
        to = std::min(to, t.l.size());
        if (from >= to) return 0;
        double sum = 0;
        for (size_t i = from; i < to; ++i) sum += double(t.l[i]) * t.l[i] + double(t.r[i]) * t.r[i];
        return float(std::sqrt(sum / double(2 * (to - from))));
    }
    void process(Take& t, int n, const std::vector<NoteEvent>& events) {
        float l[BLOCK] = {}, r[BLOCK] = {};
        TransportInfo ti;
        ti.bpm = 120;
        ti.ppqPosition = double(t.l.size()) / m_sr * 2;
        ti.playing = true;
        ti.offline = true;
        m_plugin.process(l, r, n, events, ti);
        for (int i = 0; i < n; ++i) { if (!std::isfinite(l[i])) l[i] = 0; if (!std::isfinite(r[i])) r[i] = 0; }
        t.l.insert(t.l.end(), l, l + n);
        t.r.insert(t.r.end(), r, r + n);
    }
    void run(Take& t, int frames, bool begin = false, int key = 0, int velocity = 0) {
        // What a plugin adds before the first sample is left out
        const int late = begin ? std::max(0, m_plugin.latency()) : 0;
        std::vector<NoteEvent> events;
        if (begin) events.push_back({ 0, true, key, float(velocity) / 127.f, false, 1 });
        for (int done = 0; done < frames + late; done += BLOCK) { process(t, BLOCK, events); events.clear(); }
        t.l.erase(t.l.begin(), t.l.begin() + late);
        t.r.erase(t.r.begin(), t.r.begin() + late);
    }
    void silence(int key) {
        Take t;
        process(t, BLOCK, { { 0, false, key, 0.f, false, 1 } });
        m_plugin.allNotesOff();
        for (int i = 0; i < 200; ++i) { t = {}; process(t, BLOCK, {}); if (peakOf(t.l, t.r, 0, BLOCK) < 1e-5f) break; }
    }
};

// "Piano C#3.wav": the place in the octave, and the octave that is written. false: no note there
bool noteInName(const QString& name, int& step, int& octave) {
    static const QRegularExpression re(QStringLiteral("(?:^|[\\s_\\-.(])([A-Ga-g])([#b]?)(-?\\d)(?:$|[\\s_\\-.)])"));
    QRegularExpressionMatch last;
    for (auto it = re.globalMatch(name); it.hasNext();) last = it.next();
    if (!last.hasMatch()) return false;
    static const int steps[] = { 9, 11, 0, 2, 4, 5, 7 };
    step = steps[last.captured(1).toLower().at(0).unicode() - 'a'] + (last.captured(2) == QLatin1String("#") ? 1 : last.captured(2).isEmpty() ? 0 : -1);
    octave = last.captured(3).toInt();
    return true;
}

} // namespace

Detail light() { return {}; }
Detail detailed() { return { 24, 96, 3, { 45, 90, 127 }, 6 }; }

QString folder() { return App::userDir() + QStringLiteral("/Instruments"); }

QStringList list() {
    QStringList out;
    const QDir root(folder());
    for (const QString& name : root.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::IgnoreCase)) {
        if (name.startsWith(QLatin1Char('.'))) continue;       // being made; Windows does not hide it
        const QDir d(root.filePath(name));
        for (const QString& f : d.entryList({ QStringLiteral("*.sfz") }, QDir::Files, QDir::Name)) out << d.filePath(f);
    }
    return out;
}

bool canBeSampled(const Track& t) { return t.isInstrument() && (isNative(t.type) || (t.type == InstrumentType::Vst3 && !t.pluginPath.isEmpty())); }

int makeLoop(std::vector<float>& l, std::vector<float>& r, int sr) {
    const int n = int(l.size()), fade = sr / 5, window = 2048;
    // From one to two seconds long: shorter, its turns are heard
    const int latest = n - sr, earliest = std::max(fade + window, n - 2 * sr);
    if (latest <= earliest + 100) return 0;
    // The place that looks the most like the end
    const auto alike = [&](int at, int stride) {
        double both = 0, a = 0, b = 0;
        for (int i = 1; i <= window; i += stride) {
            const double x = double(l[size_t(at - i)]) + r[size_t(at - i)], y = double(l[size_t(n - i)]) + r[size_t(n - i)];
            both += x * y;
            a += x * x;
            b += y * y;
        }
        return a > 0 && b > 0 ? both / std::sqrt(a * b) : 0.0;
    };
    int best = latest;
    double most = -2;
    for (int at = earliest; at < latest; at += 2) if (const double v = alike(at, 8); v > most) { most = v; best = at; }
    const int around = best;
    most = -2;
    for (int at = std::max(earliest, around - 8); at <= std::min(latest, around + 8); ++at) if (const double v = alike(at, 1); v > most) { most = v; best = at; }
    // The end melts into what comes before the loop. Sounds that are alike add up, others need more of both
    for (int i = 0; i < fade; ++i) {
        const float x = float(i + 1) / float(fade), c = float(std::clamp(most, 0.0, 1.0));
        const float in = c * x + (1 - c) * std::sin(x * 1.5707963f), out = c * (1 - x) + (1 - c) * std::cos(x * 1.5707963f);
        const size_t at = size_t(n - fade + i), from = size_t(best - fade + i);
        l[at] = l[at] * out + l[from] * in;
        r[at] = r[at] * out + r[from] * in;
    }
    return best;
}

QString sample(int trackId, const Detail& detail, const std::function<bool(double)>& progress, QString* error) {
    auto& a = App::get();
    const auto fail = [&](const QString& why) { if (error && error->isEmpty()) *error = why; return QString(); };
    if (error) error->clear();
    a.engine().storePluginStates();
    Track track;
    {
        auto g = a.project().lock();
        const Track* t = a.project().track(trackId);
        if (!t || !canBeSampled(*t) || detail.velocities.empty() || detail.step < 1) return fail(QStringLiteral("This instrument cannot be sampled."));
        track = *t;
    }
    // An instance of its own: the song is left alone
    const int sr = int(std::lround(a.engine().sampleRate()));
    const bool native = isNative(track.type);
    const auto plugin = PluginHost::load(native ? PluginManager::instance().nativeBundle(nativeProvides(track.type)) : track.pluginPath, true, float(sr), AudioEngine::MAX_BLOCK, error);
    if (!plugin) return fail(QStringLiteral("The plugin could not be loaded."));
    if (native) {
        if (const auto s = track.samplePath.isEmpty() ? nullptr : SampleCache::instance().get(track.samplePath)) plugin->setSound(s->left.data(), s->right.data(), s->frames(), s->sampleRate);
        AudioEngine::warmUp(*plugin, track.params, instrumentParams(track.type));
    } else if (!track.pluginState.isEmpty()) {
        plugin->loadState(track.pluginState);
    }

    Place place(track.name);
    if (!place.made()) return fail(QStringLiteral("The folder of the instruments could not be created."));

    std::vector<int> keys;
    for (int k = std::clamp(detail.lowKey, 0, 127); k <= std::min(detail.highKey, 127); k += detail.step) keys.push_back(k);
    std::vector<int> velocities = detail.velocities;
    std::sort(velocities.begin(), velocities.end());
    // Compressed without any loss when it is possible
    const auto* flac = Extensions::get().encoder(QStringLiteral("flac"));
    Recorder recorder(*plugin, sr, std::clamp(detail.held, 2.5, 30.0));
    QString text = QStringLiteral("// %1, sampled with Halfstar Studio\n<control>\ndefault_path=Samples/\n\n<global>\nampeg_attack=0\namp_veltrack=100\n").arg(track.name.simplified());
    int written = 0;
    for (size_t i = 0; i < keys.size(); ++i) {
        const auto [low, high] = reach(keys, i);
        text += QStringLiteral("\n<group>\nlokey=%1 hikey=%2 pitch_keycenter=%3\n").arg(low).arg(high).arg(keys[i]);
        for (size_t v = 0; v < velocities.size(); ++v) {
            if (progress && !progress(double(i * velocities.size() + v) / double(keys.size() * velocities.size()))) return fail(QStringLiteral("Cancelled."));
            const int velocity = std::clamp(velocities[v], 1, 127);
            Take t = recorder.record(keys[i], velocity);
            if (t.peak < 1e-5f) continue;       // it does not play there
            const double release = recorder.release(keys[i], velocity, t);
            for (auto* side : { &t.l, &t.r }) for (float& x : *side) x *= 0.9f / t.peak;
            const QString name = QStringLiteral("%1 v%2.%3").arg(keys[i], 3, 10, QLatin1Char('0')).arg(velocity).arg(flac ? QStringLiteral("flac") : QStringLiteral("wav"));
            const QString file = place.path() + QStringLiteral("/Samples/") + name;
            QString why;
            const bool ok = flac ? flac->encode(file, t.l.data(), t.r.data(), t.l.size(), sr, 24, &why) : SampleCache::writeWav(file, t.l.data(), t.r.data(), int(t.l.size()), sr, 24, &why);
            if (!ok) return fail(why);
            const int from = v == 0 ? 0 : (velocities[v - 1] + velocities[v]) / 2 + 1, to = v + 1 == velocities.size() ? 127 : (velocities[v] + velocities[v + 1]) / 2;
            // As loud as it was at this strength; around it, the player makes it softer or louder
            const double strength = velocity / 127.0, volume = 20 * std::log10(double(t.peak) / 0.9) - 40 * std::log10(strength);
            text += QStringLiteral("<region> sample=%1 lovel=%2 hivel=%3 volume=%4").arg(name).arg(from).arg(to).arg(number(volume));
            if (release > 0) text += QStringLiteral(" ampeg_release=") + number(release);
            text += t.loopStart > 0 ? QStringLiteral(" loop_mode=loop_continuous loop_start=%1 loop_end=%2\n").arg(t.loopStart).arg(t.l.size() - 1)
                  : release > 0 ? QStringLiteral(" loop_mode=no_loop\n") : QStringLiteral(" loop_mode=one_shot\n");
            ++written;
        }
    }
    if (!written) return fail(QStringLiteral("It makes no sound."));
    QString why;
    const QString file = place.finish(text, &why);
    return file.isEmpty() ? fail(why) : file;
}

QString fromRecordings(const QStringList& files, QString* error) {
    const auto fail = [&](const QString& why) { if (error) *error = why; return QString(); };
    struct Sound { QString file; double note = -1; };
    std::vector<Sound> sounds;
    int pitched = 0;
    for (const QString& f : files) {
        const SamplePtr s = SampleCache::instance().get(f);
        if (!s) continue;
        Sound x { f, analysis::note(*s) };
        int step = 0, octave = 0;
        if (noteInName(QFileInfo(f).completeBaseName(), step, octave)) {
            // Everybody counts octaves in their own way: the sound itself decides. Alone, C4 is the middle C
            const double written = (octave + 1) * 12 + step;
            if (x.note < 0) x.note = written;
            else if (const double away = std::remainder(x.note - step, 12.0); std::abs(away) > 1) x.note = step + 12 * std::round((x.note - step) / 12);
        }
        else if (!pads::role(QFileInfo(f).completeBaseName()).isEmpty()) x.note = -1;    // "Kick 3.wav": a drum has a pitch too, but is not a note
        pitched += x.note >= 0;
        sounds.push_back(x);
    }
    if (sounds.empty()) return fail(QStringLiteral("None of these files could be read as a sound."));
    const bool kit = pitched * 2 < int(sounds.size());
    QString name = sounds.size() == 1 ? QFileInfo(sounds[0].file).completeBaseName() : QFileInfo(sounds[0].file).dir().dirName();
    if (name.isEmpty()) name = QStringLiteral("Instrument");
    Place place(name);
    if (!place.made()) return fail(QStringLiteral("The folder of the instruments could not be created."));

    std::map<int, std::vector<std::pair<QString, double>>> byKey;       // the name of the copy, and how far it is from the key
    int next = 36;
    for (const Sound& s : sounds) {
        if (!kit && s.note < 0) continue;       // no pitch among notes: nobody knows where it goes
        const int key = kit ? next++ : std::clamp(int(std::lround(s.note)), 0, 127);
        if (key > 127) break;
        const QFileInfo info(s.file);
        // Names that SFZ can write
        QString base = info.completeBaseName().simplified();
        base.replace(QRegularExpression(QStringLiteral("[=<>$/\\\\]")), QStringLiteral("_"));
        QString copy = base + QLatin1Char('.') + info.suffix();
        for (int i = 2; QFileInfo::exists(place.path() + QStringLiteral("/Samples/") + copy); ++i) copy = QStringLiteral("%1 %2.%3").arg(base).arg(i).arg(info.suffix());
        if (!QFile::copy(s.file, place.path() + QStringLiteral("/Samples/") + copy)) return fail(QStringLiteral("“%1” could not be copied.").arg(info.fileName()));
        byKey[key].push_back({ copy, kit ? 0 : s.note - key });
    }
    std::vector<int> keys;
    for (const auto& [key, list] : byKey) keys.push_back(key);
    QString text = QStringLiteral("// Made with Halfstar Studio\n<control>\ndefault_path=Samples/\n\n<global>\nampeg_release=%1%2\n").arg(kit ? QStringLiteral("0.05") : QStringLiteral("0.4"), kit ? QStringLiteral(" loop_mode=one_shot pitch_keytrack=0") : QString());
    for (size_t i = 0; i < keys.size(); ++i) {
        const auto [low, high] = kit ? std::pair(keys[i], keys[i]) : reach(keys, i);
        const auto& list = byKey[keys[i]];
        // The same note several times: they take turns, as when a person plays
        for (size_t k = 0; k < list.size(); ++k)
            text += QStringLiteral("<region> sample=%1 lokey=%2 hikey=%3 pitch_keycenter=%4 tune=%5 seq_length=%6 seq_position=%7\n")
                        .arg(list[k].first).arg(low).arg(high).arg(keys[i]).arg(int(std::lround(-list[k].second * 100))).arg(list.size()).arg(k + 1);
    }
    QString why;
    const QString file = place.finish(text, &why);
    return file.isEmpty() ? fail(why) : file;
}

} // namespace halfstar::own
