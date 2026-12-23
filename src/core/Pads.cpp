#include "Pads.h"
#include "PluginManager.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <algorithm>
#include <set>

namespace halfstar::pads {

QString path(const Track& t, int pad, int which) {
    if (which > 0) return pad >= 0 && pad < int(t.padMore.size()) ? t.padMore[size_t(pad)].sounds.value(which - 1) : QString();
    return pad >= 0 && pad < int(t.padSamples.size()) ? t.padSamples[size_t(pad)] : QString();
}

QStringList sounds(const Track& t, int pad) {
    QStringList out;
    for (int i = 0; i < MOST; ++i) if (const QString p = path(t, pad, i); !p.isEmpty()) out << p;
    return out;
}

void setSounds(Track& t, int pad, const QStringList& paths) {
    if (pad < 0 || pad >= COUNT) return;
    t.padSamples.resize(COUNT);
    t.padMore.resize(COUNT);
    t.padSamples[size_t(pad)] = paths.value(0);
    t.padMore[size_t(pad)].sounds = paths.mid(1, MOST - 1);
}

int pick(const Track& t, int pad) { return pad >= 0 && pad < int(t.padMore.size()) ? t.padMore[size_t(pad)].pick : 0; }
void setPick(Track& t, int pad, int pick) {
    if (pad < 0 || pad >= COUNT) return;
    t.padMore.resize(COUNT);
    t.padMore[size_t(pad)].pick = std::clamp(pick, 0, int(PadMore::PickCount) - 1);
}

QString name(const Track& t, int pad) {
    const QString p = path(t, pad);
    return p.isEmpty() ? QStringLiteral("Pad %1").arg(pad + 1) : QFileInfo(p).completeBaseName();
}

bool empty(const Track& t) { return std::all_of(t.padSamples.begin(), t.padSamples.end(), [](const QString& p) { return p.isEmpty(); }); }

bool muted(const Track& t, int pad) { return pad >= 0 && pad < int(t.padMore.size()) && t.padMore[size_t(pad)].muted; }
bool solo(const Track& t, int pad) { return pad >= 0 && pad < int(t.padMore.size()) && t.padMore[size_t(pad)].solo; }
bool silent(const Track& t, int pad) {
    // An empty pad left in solo silences nobody
    for (int i = 0; i < int(t.padMore.size()) && !solo(t, pad); ++i) if (t.padMore[size_t(i)].solo && !path(t, i).isEmpty()) return true;
    return muted(t, pad);
}
void setMuted(Track& t, int pad, bool on) {
    if (pad < 0 || pad >= COUNT) return;
    t.padMore.resize(COUNT);
    t.padMore[size_t(pad)].muted = on;
}
void setSolo(Track& t, int pad, bool on, bool alone) {
    if (pad < 0 || pad >= COUNT) return;
    t.padMore.resize(COUNT);
    if (alone) for (PadMore& m : t.padMore) m.solo = false;
    t.padMore[size_t(pad)].solo = on;
}

int firstFree(const Track& t) {
    for (int i = 0; i < COUNT; ++i) if (path(t, i).isEmpty()) return i;
    return -1;
}

void setSound(Track& t, int pad, const QString& file) {
    if (pad < 0 || pad >= COUNT) return;
    setSounds(t, pad, file.isEmpty() ? QStringList() : QStringList { file });
    setPick(t, pad, PadMore::InTurn);
    const auto& infos = instrumentParams(InstrumentType::DrumPads);
    if (t.params.size() < infos.size()) t.params = defaultValues(infos);
    for (const int which : { PadP::Pitch, PadP::Start, PadP::Decay, PadP::Cutoff, PadP::Reverse }) t.params[size_t(param(pad, which))] = infos[size_t(param(pad, which))].def;
}

void swap(Project& p, int trackId, int a, int b) {
    Track* t = p.track(trackId);
    if (!t || !is(*t) || a == b || std::min(a, b) < 0 || std::max(a, b) >= COUNT) return;
    t->padSamples.resize(COUNT);
    std::swap(t->padSamples[size_t(a)], t->padSamples[size_t(b)]);
    t->padMore.resize(COUNT);
    std::swap(t->padMore[size_t(a)], t->padMore[size_t(b)]);
    for (int i = 0; i < PadP::Count; ++i) std::swap(t->params[size_t(param(a, i))], t->params[size_t(param(b, i))]);
    // The track it is heard on too
    for (Track& o : p.tracks) if (o.outputOf == trackId) { if (o.outputPair == a + 1) o.outputPair = b + 1; else if (o.outputPair == b + 1) o.outputPair = a + 1; }
    // What moves the settings of a pad goes with it: automation, LFOs, macros
    const auto follow = [&, prefix = QStringLiteral("tr/%1/p/").arg(trackId)](QString& id) {
        if (!id.startsWith(prefix)) return;
        const int n = id.mid(prefix.size()).toInt(), pad = n / PadP::Count;
        if (pad == a || pad == b) id = prefix + QString::number(param(pad == a ? b : a, n % PadP::Count));
    };
    for (QString& id : t->automation) follow(id);
    for (Lfo& l : p.lfos) follow(l.param);
    for (Macro& m : p.macros) for (MacroTarget& to : m.targets) follow(to.param);
    std::set<int> patterns;
    for (Clip& c : p.clips) {
        if (c.track != trackId) continue;
        if (c.type == ClipType::Notes) patterns.insert(c.patternId);
        else if (c.type == ClipType::Automation) follow(c.paramId);
    }
    for (const int id : patterns)
        if (Pattern* pat = p.pattern(id))
            for (Note& n : pat->notes) if (n.key == keyOf(a)) n.key = keyOf(b); else if (n.key == keyOf(b)) n.key = keyOf(a);
    ++p.structureVersion;
}

// ---------------------------------------------------------------------------
// Roles
// ---------------------------------------------------------------------------
QString role(const QString& text) {
    static const QList<std::pair<QString, QString>> words = {
        { "hat", "hat" }, { "kick", "kick" }, { "clap", "clap" }, { "snap", "clap" },
        { "snare", "snare" }, { "rim", "rim" }, { "shaker", "shaker" }, { "tambourine", "shaker" }, { "log drum", "bass" },
        { "perc", "perc" }, { "conga", "perc" }, { "bongo", "perc" }, { "cowbell", "perc" }, { "tom", "perc" }, { "woodblock", "perc" },
        { "metal", "perc" }, { "squeak", "perc" } };
    const QString n = text.toLower();
    // "Open Hat", "Open hi-hat", "HiHat Open 01"
    if (n.contains(QStringLiteral("hat")) && n.contains(QStringLiteral("open"))) return QStringLiteral("openhat");
    for (const auto& [word, r] : words) if (n.contains(word)) return r;
    return {};
}

int padFor(const Track& t, const QString& wanted) {
    for (int i = 0; i < COUNT; ++i) if (const QString p = path(t, i); !p.isEmpty() && role(QFileInfo(p).completeBaseName()) == wanted) return i;
    return -1;
}

// ---------------------------------------------------------------------------
// Kits
// ---------------------------------------------------------------------------
// One-shot drums of a pack, in alphabetical order
static QStringList drumsOf(const PluginDescriptor& d) {
    QStringList l;
    QDirIterator it(d.contentDir(QStringLiteral("Sounds")), { QStringLiteral("*.wav"), QStringLiteral("*.flac"), QStringLiteral("*.ogg"), QStringLiteral("*.mp3") }, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString f = it.next(), rel = f.mid(d.contentDir(QStringLiteral("Sounds")).size()).toLower();
        if (!rel.contains(QLatin1String("loop")) && !rel.contains(QLatin1String("bpm")) && !rel.contains(QLatin1String("reverse"))) l << f;
    }
    l.sort(Qt::CaseInsensitive);
    return l;
}

QList<Kit> kits() {
    QList<Kit> out;
    for (const auto* d : PluginManager::instance().providers(QStringLiteral("sounds"))) {
        std::set<QString> roles;
        for (const QString& f : drumsOf(*d)) roles.insert(role(QFileInfo(f).completeBaseName()));
        if (roles.count("kick") && roles.count("hat") && (roles.count("snare") || roles.count("clap"))) out << Kit { d->name, d->friendlyName };
    }
    return out;
}

void loadKit(Track& t, const QString& plugin) {
    const auto* d = PluginManager::instance().find(plugin);
    if (!d) return;
    std::vector<Drum> drums;
    for (const QString& f : drumsOf(*d)) drums.push_back({ f, role(QFileInfo(f).completeBaseName()) });
    fill(t, std::move(drums));
}

void fill(Track& t, std::vector<Drum> left) {
    using Fits = std::function<bool(const Drum&)>;
    const auto take = [&](const Fits& fits) {
        const auto it = std::find_if(left.begin(), left.end(), fits);
        if (it == left.end()) return QString();
        const QString file = it->file;
        left.erase(it);
        return file;
    };
    const auto as = [](const char* r) -> Fits { return [r = QString::fromLatin1(r)](const Drum& d) { return d.role == r; }; };
    const auto called = [](const char* w) -> Fits { return [w = QString::fromLatin1(w)](const Drum& d) { return QFileInfo(d.file).completeBaseName().contains(w, Qt::CaseInsensitive); }; };
    t.params = defaultValues(instrumentParams(InstrumentType::DrumPads));
    t.padSamples.assign(COUNT, QString());
    t.padMore.clear();
    // The places of General MIDI, from C3 up: kick, rim, snare, clap, snare 2...
    const std::pair<int, Fits> places[] = {
        { 0, as("kick") }, { 1, as("rim") }, { 2, as("snare") }, { 3, as("clap") }, { 6, as("hat") }, { 10, as("openhat") },
        { 13, called("crash") }, { 15, called("ride") }, { 8, as("shaker") }, { 4, as("snare") }, { 5, as("perc") }, { 7, as("perc") },
        { 9, as("kick") }, { 11, as("clap") }, { 12, as("kick") }, { 14, as("perc") } };
    for (const auto& [pad, fits] : places) t.padSamples[size_t(pad)] = take(fits);
    t.params[size_t(param(6, PadP::Level))] = t.params[size_t(param(10, PadP::Level))] = 0.6f;
    // An open hi-hat is closed by the other one
    t.params[size_t(param(6, PadP::Choke))] = t.params[size_t(param(10, PadP::Choke))] = 1;
}

} // namespace halfstar::pads
