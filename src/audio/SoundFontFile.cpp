// SoundFont files (.sf2, and .sf3 whose recordings are compressed), after the SoundFont 2.04 specification.
//
// A preset is made of zones that point to instruments, which are made of zones that point to
// recordings. Every zone holds numbered settings ("generators"): those of an instrument say what
// is played, and those of a preset are added to them.
#include "SoundBankFiles.h"

#include <QFile>
#include <QFileInfo>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <map>

namespace halfstar::soundbank::sf2 {

namespace {

enum Generator {
    StartOffset = 0, EndOffset = 1, LoopStartOffset = 2, LoopEndOffset = 3, StartCoarse = 4, ModLfoToPitch = 5, VibLfoToPitch = 6,
    ModEnvToPitch = 7, FilterCutoff = 8, FilterQ = 9, ModLfoToCutoff = 10, ModEnvToCutoff = 11, EndCoarse = 12, ModLfoToVolume = 13,
    Pan = 17, ModLfoDelay = 21, ModLfoRate = 22, VibLfoDelay = 23, VibLfoRate = 24, ModEnvDelay = 25, ModEnvAttack = 26,
    ModEnvHold = 27, ModEnvDecay = 28, ModEnvSustain = 29, ModEnvRelease = 30, VolEnvDelay = 33, VolEnvAttack = 34, VolEnvHold = 35,
    VolEnvDecay = 36, VolEnvSustain = 37, VolEnvRelease = 38, KeyToVolHold = 39, KeyToVolDecay = 40, InstrumentIndex = 41, KeyRange = 43,
    VelocityRange = 44, LoopStartCoarse = 45, FixedKey = 46, Attenuation = 48, LoopEndCoarse = 50, CoarseTune = 51, FineTune = 52,
    SampleIndex = 53, SampleModes = 54, ScaleTuning = 56, ExclusiveClass = 57, RootKey = 58, GeneratorCount = 61
};

// Values a zone has when it says nothing
constexpr int defaultOf(int g) {
    switch (g) {
    case FilterCutoff: return 13500;
    case ModLfoDelay: case VibLfoDelay: case ModEnvDelay: case ModEnvAttack: case ModEnvHold: case ModEnvDecay: case ModEnvRelease:
    case VolEnvDelay: case VolEnvAttack: case VolEnvHold: case VolEnvDecay: case VolEnvRelease: return -12000;
    case ScaleTuning: return 100;
    case FixedKey: case RootKey: return -1;
    default: return 0;
    }
}

struct Range { int low = 0, high = 127; };

struct Settings {
    std::array<int, GeneratorCount> value {};
    std::array<bool, GeneratorCount> given {};
    Range keys, velocities;
    int target = -1;        // the instrument, or the recording
    // This zone, on top of the first one of its list, which speaks for all of them
    Settings over(const Settings& all) const {
        Settings s = all;
        s.target = target;
        for (size_t i = 0; i < GeneratorCount; ++i) if (given[i]) { s.value[i] = value[i]; s.given[i] = true; }
        if (given[KeyRange]) s.keys = keys;
        if (given[VelocityRange]) s.velocities = velocities;
        return s;
    }
};

struct Recording { quint32 start, end, loopStart, loopEnd, rate; int key, correction, type; };

class File {
public:
    bool open(const QString& path, QString* error) {
        m_file.setFileName(path);
        const auto fail = [&](const char* why) { if (error) *error = QStringLiteral("Could not read \"%1\": %2").arg(QFileInfo(path).fileName(), QLatin1String(why)); return false; };
        if (!m_file.open(QIODevice::ReadOnly) || m_file.size() < 12) return fail("the file is empty or cannot be opened.");
        m_size = m_file.size();
        m_data = reinterpret_cast<const char*>(m_file.map(0, m_size));
        if (!m_data) return fail("there is not enough memory.");
        if (std::memcmp(m_data, "RIFF", 4) != 0 || std::memcmp(m_data + 8, "sfbk", 4) != 0) return fail("this is not a SoundFont.");
        for (qint64 at = 12; at + 8 <= m_size;) {
            const qint64 size = std::min<qint64>(u32(at + 4), m_size - at - 8);
            if (std::memcmp(m_data + at, "LIST", 4) == 0 && size >= 4)
                for (qint64 in = at + 12, end = at + 8 + size; in + 8 <= end;) {
                    const qint64 length = std::min<qint64>(u32(in + 4), end - in - 8);
                    m_chunks[QByteArray(m_data + in, 4)] = { in + 8, length };
                    in += 8 + length + (length & 1);
                }
            at += 8 + size + (size & 1);
        }
        for (const char* needed : { "phdr", "pbag", "pgen", "inst", "ibag", "igen", "shdr", "smpl" })
            if (!m_chunks.count(needed)) return fail("a part of it is missing.");
        // Bank by bank, as in General MIDI; the last record only marks the end
        for (int i = 0; i + 1 < count("phdr", 38); ++i) m_order.push_back(i);
        std::stable_sort(m_order.begin(), m_order.end(), [this](int a, int b) { return place(a) < place(b); });
        return m_order.empty() ? fail("it has no preset.") : true;
    }

    int presetCount() const { return int(m_order.size()); }
    QString presetName(int n) const {
        const qint64 at = record("phdr", 38, m_order[size_t(n)]);
        qsizetype length = 0;
        while (length < 20 && m_data[at + length]) ++length;
        const QString name = QString::fromLatin1(m_data + at, length).trimmed();
        const int bank = u16(at + 22);
        const QString text = name.isEmpty() ? QStringLiteral("Preset %1").arg(u16(at + 20) + 1) : name;
        return bank == 128 ? QStringLiteral("Drums · ") + text : text;
    }

    // Zones of a preset, or of an instrument
    std::vector<Settings> zones(bool ofPreset, int index) const {
        const char* list = ofPreset ? "phdr" : "inst";
        const char* bags = ofPreset ? "pbag" : "ibag";
        const char* generators = ofPreset ? "pgen" : "igen";
        const int size = ofPreset ? 38 : 22, bagAt = ofPreset ? 24 : 20, link = ofPreset ? int(InstrumentIndex) : int(SampleIndex);
        std::vector<Settings> out;
        if (index < 0 || index + 1 >= count(list, size)) return out;
        const int from = u16(record(list, size, index) + bagAt), to = std::min(int(u16(record(list, size, index + 1) + bagAt)), count(bags, 4) - 1);
        Settings all;
        for (int b = from; b < to; ++b) {
            const int first = u16(record(bags, 4, b)), last = std::min(int(u16(record(bags, 4, b + 1))), count(generators, 4));
            Settings s;
            for (int g = first; g < last; ++g) {
                const qint64 at = record(generators, 4, g);
                const int id = u16(at);
                if (id >= GeneratorCount) continue;
                s.given[size_t(id)] = true;
                if (id == KeyRange || id == VelocityRange) (id == KeyRange ? s.keys : s.velocities) = Range { std::min<int>(quint8(m_data[at + 2]), 127), std::min<int>(quint8(m_data[at + 3]), 127) };
                else if (id == link) { s.target = u16(at + 2); break; }     // always the last one
                else s.value[size_t(id)] = qint16(u16(at + 2));
            }
            if (s.target >= 0) out.push_back(s.over(all));
            else if (b == from) all = s;
        }
        return out;
    }
    int presetIndex(int n) const { return m_order[size_t(n)]; }

    bool recording(int index, Recording& r) const {
        if (index < 0 || index + 1 >= count("shdr", 46)) return false;
        const qint64 at = record("shdr", 46, index);
        r = { u32(at + 20), u32(at + 24), u32(at + 28), u32(at + 32), u32(at + 36), quint8(m_data[at + 40]), qint8(m_data[at + 41]), u16(at + 44) };
        return r.end > r.start && r.rate >= 400 && r.rate <= 384000;
    }
    std::shared_ptr<Wave> wave(const Recording& r) const {
        const auto [at, size] = m_chunks.at("smpl");
        if (r.type & 0x10) {        // .sf3: places are bytes, and the loop is counted from the start of the recording
            if (qint64(r.end) > size) return nullptr;
            auto w = decodeMemory(m_data + at + r.start, r.end - r.start);
            if (w) setLoop(*w, r.loopStart, r.loopEnd);
            return w;
        }
        if (qint64(r.end) * 2 > size) return nullptr;
        auto w = std::make_shared<Wave>();
        w->rate = float(r.rate);
        w->left.resize(r.end - r.start);
        // The lower 8 bits of 24-bit files are apart
        const auto fine = m_chunks.find("sm24");
        const bool deep = fine != m_chunks.end() && fine->second.second >= qint64(r.end);
        for (size_t i = 0; i < w->left.size(); ++i) {
            const qint64 k = qint64(r.start) + qint64(i);
            const int high = qint16(u16(at + k * 2));
            w->left[i] = deep ? float(high * 256 + quint8(m_data[fine->second.first + k])) * (1.f / 8388608.f) : float(high) * (1.f / 32768.f);
        }
        setLoop(*w, qint64(r.loopStart) - r.start, qint64(r.loopEnd) - r.start);
        return w;
    }

private:
    static void setLoop(Wave& w, qint64 from, qint64 to) {
        w.loopStart = int(std::clamp<qint64>(from, 0, w.frames()));
        w.loopEnd = int(std::clamp<qint64>(to, 0, w.frames()));
    }
    QFile m_file;
    const char* m_data = nullptr;
    qint64 m_size = 0;
    std::map<QByteArray, std::pair<qint64, qint64>> m_chunks;   // name -> place, size
    std::vector<int> m_order;

    quint16 u16(qint64 at) const { return quint16(quint8(m_data[at]) | quint8(m_data[at + 1]) << 8); }
    quint32 u32(qint64 at) const { return quint32(u16(at)) | quint32(u16(at + 2)) << 16; }
    int count(const char* chunk, int size) const { const auto it = m_chunks.find(chunk); return it == m_chunks.end() ? 0 : int(it->second.second / size); }
    // Only for an index below count()
    qint64 record(const char* chunk, int size, int index) const { return m_chunks.at(chunk).first + qint64(size) * index; }
    std::pair<int, int> place(int preset) const { const qint64 at = record("phdr", 38, preset); return { u16(at + 22), u16(at + 20) }; }    // bank, number
};

float seconds(int timecents) { return timecents <= -12000 ? 0.f : std::pow(2.f, float(std::min(timecents, 8000)) / 1200.f); }
float hertz(int cents) { return 8.176f * std::pow(2.f, float(std::clamp(cents, -16000, 13500)) / 1200.f); }

Zone zoneOf(const Settings& preset, const Settings& instrument, const Recording& r, const WavePtr& wave) {
    const auto own = [&](int g) { return instrument.given[size_t(g)] ? instrument.value[size_t(g)] : defaultOf(g); };
    const auto sum = [&](int g) { return own(g) + (preset.given[size_t(g)] ? preset.value[size_t(g)] : 0); };
    Zone z;
    z.wave = wave;
    z.lowKey = std::max(preset.keys.low, instrument.keys.low);
    z.highKey = std::min(preset.keys.high, instrument.keys.high);
    z.lowVelocity = std::max(preset.velocities.low, instrument.velocities.low);
    z.highVelocity = std::min(preset.velocities.high, instrument.velocities.high);

    const int frames = wave->frames();
    z.start = std::clamp(own(StartOffset) + own(StartCoarse) * 32768, 0, frames - 1);
    z.end = std::clamp(frames + own(EndOffset) + own(EndCoarse) * 32768, z.start + 1, frames);
    z.loopStart = std::clamp(wave->loopStart + own(LoopStartOffset) + own(LoopStartCoarse) * 32768, 0, frames);
    z.loopEnd = std::clamp(wave->loopEnd + own(LoopEndOffset) + own(LoopEndCoarse) * 32768, 0, frames);
    const int mode = own(SampleModes) & 3;
    z.loop = z.loopEnd - z.loopStart < 4 ? LoopMode::Off : mode == 1 ? LoopMode::On : mode == 3 ? LoopMode::UntilRelease : LoopMode::Off;

    z.root = own(RootKey) >= 0 ? own(RootKey) : r.key < 128 ? r.key : 60;
    z.tune = float(sum(CoarseTune) * 100 + sum(FineTune) + r.correction);
    z.keyTrack = float(sum(ScaleTuning));
    if (const int key = own(FixedKey); key >= 0) { z.tune += float(key - z.root) * z.keyTrack; z.keyTrack = 0; }

    // Files are made to be heard as the first sound cards played them: 0.4 dB for each decibel written
    z.gain = std::pow(10.f, -0.4f * float(std::clamp(sum(Attenuation), 0, 1440)) / 200.f);
    z.pan = std::clamp(float(sum(Pan)) / 500.f, -1.f, 1.f);
    z.volume.delay = seconds(sum(VolEnvDelay));
    z.volume.attack = seconds(sum(VolEnvAttack));
    z.volume.hold = seconds(sum(VolEnvHold));
    z.volume.decay = seconds(sum(VolEnvDecay));
    z.volume.sustain = std::pow(10.f, -float(std::clamp(sum(VolEnvSustain), 0, 1440)) / 200.f);
    z.volume.release = seconds(sum(VolEnvRelease));
    z.holdPerKey = float(sum(KeyToVolHold)) / 1200.f;
    z.decayPerKey = float(sum(KeyToVolDecay)) / 1200.f;

    z.modulation.delay = seconds(sum(ModEnvDelay));
    z.modulation.attack = seconds(sum(ModEnvAttack));
    z.modulation.hold = seconds(sum(ModEnvHold));
    z.modulation.decay = seconds(sum(ModEnvDecay));
    z.modulation.sustain = 1.f - float(std::clamp(sum(ModEnvSustain), 0, 1000)) / 1000.f;
    z.modulation.release = seconds(sum(ModEnvRelease));
    z.envelopeToPitch = float(sum(ModEnvToPitch));
    z.envelopeToCutoff = float(sum(ModEnvToCutoff));
    z.wobbleToCutoff = float(sum(ModLfoToCutoff));
    const int cutoff = sum(FilterCutoff);
    if (cutoff < 13500 || z.envelopeToCutoff < 0 || z.wobbleToCutoff != 0) z.cutoff = hertz(cutoff);
    z.resonance = float(std::clamp(sum(FilterQ), 0, 960)) / 10.f;
    z.vibratoRate = hertz(sum(VibLfoRate));
    z.vibratoDelay = seconds(sum(VibLfoDelay));
    z.vibratoDepth = float(sum(VibLfoToPitch));
    z.wobbleRate = hertz(sum(ModLfoRate));
    z.wobbleDelay = seconds(sum(ModLfoDelay));
    z.wobbleToPitch = float(sum(ModLfoToPitch));
    z.wobbleToVolume = float(sum(ModLfoToVolume)) / 10.f;
    z.group = z.cutBy = std::max(0, own(ExclusiveClass));
    return z;
}

} // namespace

QStringList presets(const QString& path, QString* error) {
    File f;
    QStringList names;
    if (f.open(path, error)) for (int i = 0; i < f.presetCount(); ++i) names << f.presetName(i);
    return names;
}

std::shared_ptr<Preset> load(const QString& path, int index, QString* error) {
    File f;
    if (!f.open(path, error)) return nullptr;
    index = std::clamp(index, 0, f.presetCount() - 1);
    auto preset = std::make_shared<Preset>();
    preset->name = f.presetName(index);
    std::map<int, WavePtr> waves;       // several zones often share a recording
    qint64 bytes = 0;
    for (const Settings& p : f.zones(true, f.presetIndex(index)))
        for (const Settings& i : f.zones(false, p.target)) {
            Recording r;
            if (!f.recording(i.target, r)) continue;
            if (std::max(p.keys.low, i.keys.low) > std::min(p.keys.high, i.keys.high) || std::max(p.velocities.low, i.velocities.low) > std::min(p.velocities.high, i.velocities.high)) continue;
            auto it = waves.find(i.target);
            if (it == waves.end()) {
                bytes += qint64(r.end - r.start) * 4;
                if (bytes > MAX_BYTES) { if (error) *error = QStringLiteral("“%1” is too big for the memory.").arg(preset->name); return nullptr; }
                it = waves.emplace(i.target, f.wave(r)).first;
            }
            if (it->second && preset->zones.size() < 20000) preset->zones.push_back(zoneOf(p, i, r, it->second));
        }
    return preset;
}

} // namespace halfstar::soundbank::sf2
