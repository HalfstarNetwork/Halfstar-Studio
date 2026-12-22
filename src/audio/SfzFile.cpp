// SFZ files: a text that lists recordings, and for which notes each one is played (sfzformat.com).
//
// <region> is a zone. What is written under <group>, <master> and <global> is shared by the regions
// that follow. The opcodes that change nothing to how an instrument sounds at rest (what a wheel or
// a pedal moves, for instance) are left out: such a file still plays.
#include "SoundBankFiles.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QMap>
#include <QRegularExpression>
#include <algorithm>
#include <cmath>
#include <set>

namespace halfstar::soundbank::sfz {

namespace {

using Opcodes = QHash<QString, QString>;

struct Text {
    std::vector<Opcodes> regions;       // with what they inherit
    Opcodes control;
    QStringList included;               // other SFZ files
};

// "c#4", "Db3", "60": C4 is 60. -1: not a note
int noteNumber(const QString& text) {
    bool number = false;
    const int n = text.toInt(&number);
    if (number) return n;
    static const QRegularExpression re(QStringLiteral("^([a-gA-G])([#b]?)(-?\\d)$"));
    const auto m = re.match(text.trimmed());
    if (!m.hasMatch()) return -1;
    static const int steps[] = { 9, 11, 0, 2, 4, 5, 7 };
    const int step = steps[m.captured(1).toLower().at(0).unicode() - 'a'] + (m.captured(2) == QLatin1String("#") ? 1 : m.captured(2).isEmpty() ? 0 : -1);
    return (m.captured(3).toInt() + 1) * 12 + step;
}

// A path of the file, written on Windows more often than not: the case of the letters may be wrong
QString existing(const QString& path) {
    if (QFileInfo::exists(path)) return path;
    const QFileInfo info(path);
    if (info.path() == path || info.fileName().isEmpty()) return {};
    const QString folder = QFileInfo::exists(info.path()) ? info.path() : existing(info.path());
    if (folder.isEmpty()) return {};
    for (const QString& name : QDir(folder).entryList(QDir::AllEntries | QDir::NoDotAndDotDot))
        if (name.compare(info.fileName(), Qt::CaseInsensitive) == 0) return folder + QLatin1Char('/') + name;
    return {};
}

// The same for every way to write the path of a file: on Windows, "LOUD.WAV" is "Loud.wav"
QString identity(const QString& file) {
#ifdef _WIN32
    return file.toLower();
#else
    return file;
#endif
}

class Reader {
public:
    Text out;

    bool read(const QString& path, int depth = 0) {
        QFile f(path);
        if (depth > 16 || f.size() > (16 << 20) || !f.open(QIODevice::ReadOnly)) return false;
        QString text = QString::fromUtf8(f.readAll());
        static const QRegularExpression comments(QStringLiteral("/\\*.*?\\*/"), QRegularExpression::DotMatchesEverythingOption);
        text.remove(comments);
        for (QString line : text.split(QLatin1Char('\n'))) {
            if (const qsizetype at = line.indexOf(QLatin1String("//")); at >= 0) line.truncate(at);
            line = line.trimmed();
            if (line.isEmpty()) continue;
            if (line.startsWith(QLatin1String("#define"))) {
                const QStringList parts = line.simplified().split(QLatin1Char(' '));
                if (parts.size() >= 3 && parts[1].startsWith(QLatin1Char('$')) && parts[1].size() > 1) m_defined.insert(parts[1], parts[2]);
                continue;
            }
            // The longest names first: $KEYS is not $KEY and an S
            if (line.contains(QLatin1Char('$')))
                for (auto it = m_defined.constEnd(); it != m_defined.constBegin();) { --it; line.replace(it.key(), it.value()); }
            if (line.startsWith(QLatin1String("#include"))) {
                const QString name = line.section(QLatin1Char('"'), 1, 1).replace(QLatin1Char('\\'), QLatin1Char('/'));
                if (m_root.isEmpty()) m_root = QFileInfo(path).absolutePath();
                const QString file = existing(QDir::cleanPath(m_root + QLatin1Char('/') + name));
                if (!name.isEmpty() && !file.isEmpty() && out.included.size() < 2000) { out.included << file; read(file, depth + 1); }
                continue;
            }
            parse(line);
        }
        if (depth == 0) closeRegion();
        return true;
    }

private:
    QMap<QString, QString> m_defined;   // sorted: a name comes before those it begins
    QString m_root;
    Opcodes m_global, m_master, m_group, m_region;
    Opcodes* m_current = nullptr;

    void closeRegion() {
        if (m_current != &m_region || out.regions.size() >= 100000) return;
        Opcodes all = m_global;
        for (const Opcodes* o : { &m_master, &m_group, &m_region }) for (auto it = o->constBegin(); it != o->constEnd(); ++it) all.insert(it.key(), it.value());
        // The folder that was given when the region was written
        all.insert(QStringLiteral("default_path"), out.control.value(QStringLiteral("default_path")));
        out.regions.push_back(all);
    }
    void open(const QString& name) {
        closeRegion();
        m_current = nullptr;
        if (name == QLatin1String("control")) m_current = &out.control;
        else if (name == QLatin1String("global")) { m_global.clear(); m_master.clear(); m_group.clear(); m_current = &m_global; }
        else if (name == QLatin1String("master")) { m_master.clear(); m_group.clear(); m_current = &m_master; }
        else if (name == QLatin1String("group")) { m_group.clear(); m_current = &m_group; }
        else if (name == QLatin1String("region")) { m_region.clear(); m_current = &m_region; }
    }
    // Headers and opcodes follow each other; a value may hold spaces, up to the next opcode
    void parse(const QString& line) {
        static const QRegularExpression piece(QStringLiteral("<(\\w+)>|(\\w+)=(.*?)(?=\\s+\\w+=|\\s*<\\w+>|$)"));
        for (auto it = piece.globalMatch(line); it.hasNext();) {
            const auto m = it.next();
            if (m.hasCaptured(1) && !m.captured(1).isEmpty()) open(m.captured(1).toLower());
            else if (m_current) m_current->insert(m.captured(2).toLower(), m.captured(3).trimmed());
        }
    }
};

float number(const Opcodes& o, const char* name, float otherwise) {
    const auto it = o.constFind(QLatin1String(name));
    if (it == o.constEnd()) return otherwise;
    bool ok = false;
    const float v = it->toFloat(&ok);
    return ok && std::isfinite(v) ? v : otherwise;
}

int whole(const Opcodes& o, const char* name, int otherwise) { return int(std::clamp(number(o, name, float(otherwise)), -1e9f, 1e9f)); }

int key(const Opcodes& o, const char* name, int otherwise) {
    const auto it = o.constFind(QLatin1String(name));
    const int n = it == o.constEnd() ? -1 : noteNumber(*it);
    return n < 0 ? otherwise : n;
}

QString noteText(int key) {
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return QStringLiteral("%1%2").arg(QLatin1String(names[key % 12])).arg(key / 12 - 1);
}

// Is it heard when a key is hit, with every wheel and pedal at rest?
bool atRest(const Opcodes& o, const Opcodes& control) {
    const QString trigger = o.value(QStringLiteral("trigger"), QStringLiteral("attack"));
    if (trigger != QLatin1String("attack") && trigger != QLatin1String("first")) return false;
    static const QRegularExpression limit(QStringLiteral("^(on_)?(lo|hi)(hd)?cc(\\d+)$"));
    for (auto it = o.constBegin(); it != o.constEnd(); ++it) {
        const auto m = limit.match(it.key());
        if (!m.hasMatch()) continue;
        if (!m.captured(1).isEmpty()) return false;     // begins with a pedal, not with a key
        const int cc = m.captured(4).toInt();
        const float full = m.captured(3).isEmpty() ? 127.f : 1.f;
        float now = cc == 7 ? 100.f / 127 : cc == 10 || cc == 8 ? 64.f / 127 : cc == 11 ? 1.f : 0.f;
        if (const QString set = control.value(QStringLiteral("set_cc%1").arg(cc)); !set.isEmpty()) now = set.toFloat() / 127.f;
        if (const QString set = control.value(QStringLiteral("set_hdcc%1").arg(cc)); !set.isEmpty()) now = set.toFloat();
        const float at = it->toFloat() / full;
        if (m.captured(2) == QLatin1String("lo") ? now < at - 1e-4f : now > at + 1e-4f) return false;
    }
    return !o.contains(QStringLiteral("sw_down")) && !o.contains(QStringLiteral("sw_previous"));
}

// Keys that choose an articulation (sustained, plucked, short...): each one is a preset here
struct Switches {
    std::vector<int> keys;      // the one that is chosen at first, then the others; empty: a single preset
    QStringList names;
};

Switches switchesOf(const Text& t) {
    Switches s;
    std::set<int> keys;
    QHash<int, QString> labels;
    int first = -1;
    for (const Opcodes& o : t.regions) {
        if (first < 0) first = key(o, "sw_default", -1);
        const int k = key(o, "sw_last", -1);
        if (k < 0 || k > 127 || !atRest(o, t.control)) continue;
        keys.insert(k);
        if (const QString label = o.value(QStringLiteral("sw_label")); !label.isEmpty()) labels.insert(k, label);
    }
    if (keys.size() < 2) return s;
    if (keys.count(first)) s.keys.push_back(first);
    for (const int k : keys) if (k != first) s.keys.push_back(k);
    for (const int k : s.keys) s.names << labels.value(k, QStringLiteral("Articulation %1").arg(noteText(k)));
    return s;
}

QString samplePath(const Opcodes& o, const QString& folder) {
    QString name = o.value(QStringLiteral("sample"));
    if (name.isEmpty() || name.startsWith(QLatin1Char('*'))) return {};     // "*sine": made by the player
    name.prepend(o.value(QStringLiteral("default_path")));
    name.replace(QLatin1Char('\\'), QLatin1Char('/'));
    return QDir::cleanPath(QDir::isAbsolutePath(name) ? name : folder + QLatin1Char('/') + name);
}

Envelope envelope(const Opcodes& o, const QByteArray& prefix, float sustain) {
    const auto get = [&](const char* stage, float otherwise) { return std::clamp(number(o, (prefix + stage).constData(), otherwise), 0.f, 100.f); };
    Envelope e;
    e.delay = get("delay", 0);
    e.attack = get("attack", 0);
    e.hold = get("hold", 0);
    e.decay = get("decay", 0);
    e.sustain = get("sustain", sustain) / 100.f;
    e.release = get("release", 0.001f);
    return e;
}

Zone zoneOf(const Opcodes& o, const Opcodes& control, const WavePtr& wave) {
    Zone z;
    z.wave = wave;
    const int offset = whole(control, "note_offset", 0) + 12 * whole(control, "octave_offset", 0);
    const int one = key(o, "key", -1);
    z.lowKey = key(o, "lokey", one >= 0 ? one : 0) + (one >= 0 || o.contains(QStringLiteral("lokey")) ? offset : 0);
    z.highKey = key(o, "hikey", one >= 0 ? one : 127) + (one >= 0 || o.contains(QStringLiteral("hikey")) ? offset : 0);
    z.lowVelocity = whole(o, "lovel", 0);
    z.highVelocity = whole(o, "hivel", 127);
    z.root = key(o, "pitch_keycenter", one >= 0 ? one : 60) + offset;
    if (o.value(QStringLiteral("pitch_keycenter")) == QLatin1String("sample") && wave->root >= 0) z.root = wave->root;

    const int frames = wave->frames();
    z.start = std::clamp(whole(o, "offset", 0), 0, frames - 1);
    z.end = std::clamp(whole(o, "end", frames - 1), z.start, frames - 1) + 1;
    const auto loopOpcode = [&](const char* name, const char* old, int otherwise) { return whole(o, name, whole(o, old, otherwise)); };
    z.loopStart = std::clamp(loopOpcode("loop_start", "loopstart", wave->loopStart), 0, frames);
    z.loopEnd = std::clamp(loopOpcode("loop_end", "loopend", wave->loopEnd - 1), -1, frames - 1) + 1;
    const QString mode = o.value(QStringLiteral("loop_mode"), o.value(QStringLiteral("loopmode")));
    z.oneShot = mode == QLatin1String("one_shot");
    if (mode == QLatin1String("loop_sustain")) z.loop = LoopMode::UntilRelease;
    else if (mode == QLatin1String("loop_continuous") || (mode.isEmpty() && wave->loopEnd > wave->loopStart)) z.loop = LoopMode::On;
    if (z.loop != LoopMode::Off && z.loopEnd <= z.loopStart) { z.loopStart = z.start; z.loopEnd = z.end; }
    if (z.loopEnd - z.loopStart < 4) z.loop = LoopMode::Off;

    z.tune = std::clamp(number(o, "tune", number(o, "pitch", 0)), -9600.f, 9600.f) + 100 * std::clamp(number(o, "transpose", 0), -127.f, 127.f);
    z.keyTrack = std::clamp(number(o, "pitch_keytrack", 100), -1200.f, 1200.f);
    const float db = number(o, "volume", 0) + number(o, "group_volume", 0) + number(o, "master_volume", 0) + number(o, "global_volume", 0);
    z.gain = std::pow(10.f, std::clamp(db, -144.f, 24.f) / 20.f) * std::clamp(number(o, "amplitude", 100), 0.f, 400.f) / 100.f;
    z.pan = std::clamp(number(o, "pan", 0) / 100.f, -1.f, 1.f);
    z.velocityTrack = std::clamp(number(o, "amp_veltrack", 100) / 100.f, 0.f, 1.f);

    z.volume = envelope(o, "ampeg_", 100);
    // The decay is written as the time to reach the sustain, and kept as the time to fall by 100 dB
    if (z.volume.sustain < 0.999f && z.volume.decay > 0) z.volume.decay *= 100.f / std::min(100.f, -20.f * std::log10(std::max(z.volume.sustain, 1e-5f)));
    const QString filter = o.value(QStringLiteral("fil_type"), QStringLiteral("lpf_2p"));
    if (filter.startsWith(QLatin1String("lpf"))) z.cutoff = std::clamp(number(o, "cutoff", 0), 0.f, 22000.f);
    z.resonance = std::clamp(number(o, "resonance", 0), 0.f, 40.f);
    z.modulation = envelope(o, "fileg_", 100);
    z.envelopeToCutoff = std::clamp(number(o, "fileg_depth", 0), -12000.f, 12000.f);
    if (z.envelopeToCutoff == 0 && number(o, "pitcheg_depth", 0) != 0) {
        z.modulation = envelope(o, "pitcheg_", 100);
        z.envelopeToPitch = std::clamp(number(o, "pitcheg_depth", 0), -12000.f, 12000.f);
    }
    z.vibratoRate = std::clamp(number(o, "pitchlfo_freq", 0), 0.f, 40.f);
    z.vibratoDelay = std::clamp(number(o, "pitchlfo_delay", 0), 0.f, 100.f);
    z.vibratoDepth = std::clamp(number(o, "pitchlfo_depth", 0), -1200.f, 1200.f);
    z.wobbleRate = std::clamp(number(o, "amplfo_freq", 0), 0.f, 40.f);
    z.wobbleDelay = std::clamp(number(o, "amplfo_delay", 0), 0.f, 100.f);
    z.wobbleToVolume = std::clamp(number(o, "amplfo_depth", 0), -40.f, 40.f);

    z.group = whole(o, "group", whole(o, "polyphony_group", 0));
    z.cutBy = whole(o, "off_by", whole(o, "offby", 0));
    z.turns = std::clamp(whole(o, "seq_length", 1), 1, 100);
    z.turn = std::clamp(whole(o, "seq_position", 1), 1, 100);
    z.lowChance = number(o, "lorand", 0);
    z.highChance = number(o, "hirand", 1);
    return z;
}

bool readText(const QString& path, Text& t, QString* error) {
    Reader r;
    const bool ok = r.read(path) && !r.out.regions.empty();
    if (!ok && error) *error = QStringLiteral("Could not read \"%1\": there is no sound in it.").arg(QFileInfo(path).fileName());
    t = std::move(r.out);
    return ok;
}

} // namespace

QStringList presets(const QString& path, QString* error) {
    Text t;
    if (!readText(path, t, error)) return {};
    const Switches s = switchesOf(t);
    return s.names.isEmpty() ? QStringList { QFileInfo(path).completeBaseName() } : s.names;
}

std::shared_ptr<Preset> load(const QString& path, int index, QString* error) {
    Text t;
    if (!readText(path, t, error)) return nullptr;
    const Switches s = switchesOf(t);
    const int chosen = s.keys.empty() ? -1 : s.keys[size_t(std::clamp(index, 0, int(s.keys.size()) - 1))];
    const QString folder = QFileInfo(path).absolutePath();

    std::vector<std::pair<const Opcodes*, size_t>> used;    // region -> its recording
    std::vector<WaveJob> jobs;
    QHash<QString, size_t> places;
    QHash<QString, QString> found;
    int lost = 0;
    qint64 bytes = 0;
    for (const Opcodes& o : t.regions) {
        if (!atRest(o, t.control) || whole(o, "end", 0) < 0) continue;
        if (const int k = key(o, "sw_last", -1); chosen >= 0 && k >= 0 && k != chosen) continue;
        const QString written = samplePath(o, folder);
        if (written.isEmpty()) continue;
        const auto seen = found.constFind(written);     // hundreds of regions share a few sounds
        const QString file = seen != found.constEnd() ? *seen : (found[written] = existing(written)), same = identity(file.isEmpty() ? written : file);
        auto it = places.constFind(same);
        if (it == places.constEnd()) {
            if (file.isEmpty()) ++lost;
            bytes += file.isEmpty() ? 0 : QFileInfo(file).size();
            it = places.insert(same, jobs.size());
            jobs.push_back({ file, nullptr });
        }
        used.push_back({ &o, *it });
    }
    // On the disk they take at most as much as in memory
    if (bytes > MAX_BYTES) { if (error) *error = QStringLiteral("\"%1\" is too big for the memory.").arg(QFileInfo(path).fileName()); return nullptr; }
    decodeAll(jobs);

    auto preset = std::make_shared<Preset>();
    preset->name = s.names.isEmpty() ? QFileInfo(path).completeBaseName() : s.names[std::clamp<qsizetype>(index, 0, s.names.size() - 1)];
    for (const auto& [o, at] : used) if (jobs[at].wave) preset->zones.push_back(zoneOf(*o, t.control, jobs[at].wave));
    if (error && preset->zones.empty()) *error = QStringLiteral("None of the sounds of \"%1\" were found. They have to stay next to it, in their folders.").arg(QFileInfo(path).fileName());
    else if (error && lost) *error = QStringLiteral("%1 sounds of \"%2\" are missing.").arg(lost).arg(QFileInfo(path).fileName());
    return preset->zones.empty() ? nullptr : preset;
}

QStringList files(const QString& path) {
    Text t;
    if (!readText(path, t, nullptr)) return {};
    const QString folder = QFileInfo(path).absolutePath();
    QMap<QString, QString> all;
    for (const QString& file : t.included) all.insert(identity(file), file);
    QHash<QString, QString> found;      // hundreds of regions share a few sounds
    for (const Opcodes& o : t.regions) {
        const QString written = samplePath(o, folder);
        if (written.isEmpty() || found.contains(written)) continue;
        const QString file = found[written] = existing(written);
        if (!file.isEmpty()) all.insert(identity(file), file);
    }
    return all.values();
}

} // namespace halfstar::soundbank::sfz
