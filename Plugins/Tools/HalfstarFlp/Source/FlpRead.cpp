#include "Flp.h"

#include <QDir>
#include <QFileInfo>
#include <QVersionNumber>
#include <algorithm>
#include <cmath>
#include <map>
#include <set>

namespace halfstar::flp {

namespace {

struct Channel {
    int type = Sampler;
    bool on = true;
    QString name, plugin, sample;
    int insert = 0, level = USUAL, pan = FULL / 2;
    int cents = 0, root = 60;   // root: the key that plays the sound as it is
    uint32_t color = 0;
    int track = 0;              // its track in Halfstar
};
struct PatternIn {
    QString name;
    std::map<int, std::vector<Note>> notes;     // by channel
    std::map<int, int> made;                    // by channel: the pattern in Halfstar
    int length = 0;                             // of the longest place it has in the playlist
};
struct Insert { QString name; int level = FULL, pan = 0, bus = 0; };

// The folder where FL Studio keeps its own sounds, when it is installed on this computer
QStringList factoryFolders() {
    static const QStringList list = [] {
        QStringList l;
        for (const char* root : { "C:/Program Files/Image-Line", "C:/Program Files (x86)/Image-Line", "/Applications" })
            for (const QString& d : QDir(QString::fromLatin1(root)).entryList({ QStringLiteral("FL Studio*") }, QDir::Dirs, QDir::Name | QDir::Reversed)) {
                const QString base = QString::fromLatin1(root) + QLatin1Char('/') + d;
                for (const char* data : { "/Data", "/Contents/Resources/FL/Data" }) if (QDir(base + QString::fromLatin1(data)).exists()) l << base + QString::fromLatin1(data);
            }
        return l;
    }();
    return list;
}

QString soundAt(QString path, const QString& folder, bool* factory) {
    path.replace(QLatin1Char('\\'), QLatin1Char('/'));
    *factory = path.startsWith(QLatin1Char('%'));
    if (!*factory) return exchange::findSound(path, folder);
    // "%FLStudioFactoryData%/Data/Patches/..." or "%FLStudioData%/Patches/..."
    QString rest = path.section(QLatin1Char('%'), 2);
    if (const qsizetype at = rest.indexOf(QLatin1String("/Patches/")); at >= 0) rest = rest.mid(at);
    for (const QString& data : factoryFolders()) if (QFileInfo(data + rest).isFile()) return data + rest;
    return exchange::findSound(rest.section(QLatin1Char('/'), -1), folder);
}

// Place of a fader of Halfstar for a gain
float fader(float gain) { return std::clamp(std::sqrt(std::max(0.f, gain) / 1.4125f), 0.f, 1.f); }

// "Kick Basic, FPC Egg 2 and 3 others"
QString listed(const std::set<QString>& names) {
    QStringList l(names.begin(), names.end());
    if (l.size() > 6) { const auto more = l.size() - 5; l = l.mid(0, 5); return l.join(QStringLiteral(", ")) + QStringLiteral(" and %1 others").arg(more); }
    return l.join(QStringLiteral(", "));
}

} // namespace

bool read(const QString& path, Project& p, QStringList* notes, QString* error) {
    File file;
    if (!load(path, file, error)) return false;
    const QString folder = QFileInfo(path).absolutePath();
    const auto ticks = [&](double t) { return toTicks(t * PPQ / file.ppq); };
    const auto tell = [&](const QString& s) { if (notes) *notes << s; };

    QVersionNumber version;
    for (const Event& e : file.events) if (e.id == Version) version = QVersionNumber::fromString(QString::fromLatin1(e.data.constData()));
    const bool wide = version >= QVersionNumber(11, 5);
    const auto text = [&](const QByteArray& d) {
        if (!wide) return QString::fromLatin1(d.constData());
        QString s;
        for (qsizetype i = 0; i + 1 < d.size() && number(d, i, 2); i += 2) s += QChar(ushort(number(d, i, 2)));
        return s;
    };

    std::map<int, Channel> channels;
    std::map<int, PatternIn> patterns;
    std::map<int, Insert> inserts;
    struct Item { int start, what, length, track, from; bool muted; };
    std::vector<Item> items;
    std::set<int> silentTracks;
    std::vector<Marker> markers;
    std::set<QString> effects;
    int channel = -1, pattern = 0, insert = -1, arrangements = 0, markerPlace = 0, numerator = 4, denominator = 4, automations = 0;
    bool inMixer = false;
    double bpm = 0;
    for (const Event& e : file.events) {
        Channel* c = channel >= 0 && !inMixer ? &channels[channel] : nullptr;
        switch (e.id) {
        case Tempo: bpm = e.value / 1000.0; break;
        case OldTempo: if (bpm <= 0) bpm = e.value; break;
        case OldTempoFine: if (version < QVersionNumber(3, 4)) break; bpm = std::floor(bpm) + e.value / 1000.0; break;
        case Numerator: numerator = int(e.value); break;
        case Denominator: denominator = int(e.value); break;
        case Title: if (const QString t = text(e.data).trimmed(); !t.isEmpty()) p.title = t; break;
        case NewPattern: pattern = int(e.value); break;
        case PatternName: patterns[pattern].name = text(e.data).trimmed(); break;
        case Notes:
            for (qsizetype at = 0; at + 24 <= e.data.size(); at += 24) {
                Note n;
                n.start = ticks(number(e.data, at, 4));
                const int length = ticks(number(e.data, at + 8, 4));
                n.length = length > 0 ? length : TICKS_PER_STEP;        // no length: a step
                n.key = std::clamp(int(number(e.data, at + 12, 2)), 0, 127);
                n.slide = number(e.data, at + 4, 2) & 8;
                n.velocity = std::clamp(float(number(e.data, at + 21, 1)) / 128.f, 0.01f, 1.f);
                patterns[pattern].notes[int(number(e.data, at + 6, 2))].push_back(n);
            }
            break;
        case Step:      // a step of the step sequencer, written with its channel
            if (channel >= 0) {
                Note n;
                n.start = int(e.value & 0xff) * TICKS_PER_STEP;
                n.length = TICKS_PER_STEP;
                n.velocity = 100 / 128.f;
                patterns[pattern].notes[channel].push_back(n);
            }
            break;
        case NewChannel: channel = int(e.value); channels[channel]; break;
        case ChannelType: if (c) c->type = int(e.value); break;
        case ChannelOn: if (c) c->on = e.value; break;
        case MixerSlot: if (c) c->insert = int(int8_t(e.value)); break;
        case ChannelColor: if (c) c->color = e.value; break;
        case ChannelName: if (c && c->name.isEmpty()) c->name = text(e.data).trimmed(); break;
        case PluginName: if (c) { if (const QString n = text(e.data).trimmed(); !n.isEmpty()) c->name = n; } break;
        case PluginKind:
            if (c) c->plugin = text(e.data).trimmed();
            else if (const QString n = text(e.data).trimmed(); inMixer && !n.isEmpty()) effects.insert(n == QLatin1String("Fruity Wrapper") ? QStringLiteral("a VST") : n);
            break;
        case RootKey: if (c) c->root = std::clamp(int(e.value), 0, 127); break;
        case SampleFile: if (c) c->sample = text(e.data).trimmed(); break;
        case Levels: if (c) { c->pan = int(number(e.data, 0, 4)); c->level = int(number(e.data, 4, 4)); c->cents = int(int32_t(number(e.data, 8, 4))); } break;
        case NewArrangement: ++arrangements; break;
        case Playlist: {
            if (arrangements > 1) break;
            // The items grew with the versions: 32 bytes, then 60, then more. The same number is at the same place in all of them
            int size = 0;
            for (const int s : { 32, 60, 80, 88, 96 }) {
                if (size || e.data.isEmpty() || e.data.size() % s) continue;
                bool fits = true;
                for (qsizetype at = 0; at < e.data.size() && fits; at += s) fits = number(e.data, at + 4, 2) == PATTERN_BASE;
                if (fits) size = s;
            }
            if (!size && !e.data.isEmpty()) { tell(QStringLiteral("The playlist of this version of FL Studio is not known yet: the patterns are placed one after the other.")); break; }
            for (qsizetype at = 0; size && at + size <= e.data.size(); at += size) {
                Item i;
                i.start = ticks(number(e.data, at, 4));
                i.what = int(number(e.data, at + 6, 2));
                i.length = ticks(number(e.data, at + 8, 4));
                i.track = int(number(e.data, at + 12, 2));
                i.muted = number(e.data, at + 18, 2) & 0x2000;
                // From where a pattern plays; two values of -1 say from its beginning
                const uint32_t from = number(e.data, at + 24, 4);
                i.from = i.what > PATTERN_BASE && from != 0xffffffff && from != 0xbf800000 ? ticks(from) : 0;
                items.push_back(i);
            }
            break;
        }
        case PlaylistTrack:
            if (arrangements <= 1 && e.data.size() > 12 && e.data[12] == 0) silentTracks.insert(int(number(e.data, 0, 4)));
            break;
        case MarkerPlace: markerPlace = int(e.value & 0x7ffffff); break;       // the highest bits say what kind it is
        case MarkerName: if (arrangements <= 1) if (const QString n = text(e.data).trimmed(); !n.isEmpty()) markers.push_back({ ticks(markerPlace), n }); break;
        case InsertStart: inMixer = true; ++insert; inserts[insert]; break;
        case InsertName: inserts[std::max(0, insert)].name = text(e.data).trimmed(); break;
        case MixerValues:
            for (qsizetype at = 0; at + 12 <= e.data.size(); at += 12) {
                const int what = int(number(e.data, at + 4, 1)), where = int(number(e.data, at + 6, 2)) >> 6 & 0x7f, value = int(int32_t(number(e.data, at + 8, 4)));
                if (const auto it = inserts.find(where); it != inserts.end()) { if (what == 192) it->second.level = value; else if (what == 193) it->second.pan = value; }
            }
            break;
        default: break;
        }
    }
    if (channels.empty()) { if (error) *error = QStringLiteral("There is no channel in this project."); return false; }

    // ---- Song ----
    if (bpm > 0) p.bpm = std::clamp(bpm, 20.0, 400.0);
    if (const TimeSignature m { numerator, denominator }; m.valid()) p.meter = m;
    else tell(QStringLiteral("The song counts in %1/%2, which Halfstar does not know: its bars are in 4/4.").arg(numerator).arg(denominator));
    const int bar = p.meter.barTicks();
    // Without a playlist, the patterns are heard one after the other
    const auto endOf = [&](const PatternIn& x) { int end = 0; for (const auto& [id, list] : x.notes) for (const Note& n : list) end = std::max(end, n.start + 1); return p.meter.roundUp(std::max(1, end)); };
    if (std::none_of(items.begin(), items.end(), [&](const Item& i) { return i.what <= PATTERN_BASE || (patterns.count(i.what - PATTERN_BASE) && !patterns[i.what - PATTERN_BASE].notes.empty()); })) {
        items.clear();
        int at = 0;
        for (const auto& [id, x] : patterns) if (!x.notes.empty()) { items.push_back({ at, PATTERN_BASE + id, endOf(x), LAST_TRACK, 0, false }); at = std::min(MAX_TICKS, at + endOf(x)); }
        if (items.size() > 1) tell(QStringLiteral("The playlist is empty: the patterns are placed one after the other."));
    }
    for (const Item& i : items) if (i.what > PATTERN_BASE) { auto& x = patterns[i.what - PATTERN_BASE]; x.length = std::max({ x.length, i.from + i.length, endOf(x) }); }

    // ---- Channels ----
    std::set<int> used, placed;
    for (const Item& i : items) placed.insert(i.what - PATTERN_BASE);
    std::set<QString> aside;
    for (const auto& [id, x] : patterns) {
        if (!x.notes.empty() && !placed.count(id)) { aside.insert(x.name.isEmpty() ? QStringLiteral("Pattern %1").arg(id) : x.name); continue; }
        for (const auto& [c, list] : x.notes) if (!list.empty()) used.insert(c);
    }
    for (const Item& i : items) if (i.what < PATTERN_BASE) used.insert(i.what);
    std::map<int, int> sharing;
    for (const int id : used) if (channels.count(id) && channels[id].insert > 0) ++sharing[channels[id].insert];
    std::set<QString> replaced, similar, missing, layers;
    for (auto& [id, c] : channels) {
        if (c.type == Automation) { ++automations; continue; }
        if (!used.count(id)) continue;
        QString name = c.name;
        if (name.isEmpty()) name = c.sample.isEmpty() ? c.plugin : QFileInfo(QString(c.sample).replace(QLatin1Char('\\'), QLatin1Char('/'))).completeBaseName();
        const bool audio = std::any_of(items.begin(), items.end(), [&, channel = id](const Item& i) { return i.what == channel; });
        Track& t = p.addTrack(audio ? TrackKind::Audio : TrackKind::Instrument, InstrumentType::Sampler, name);
        c.track = t.id;
        // Colours are blue, green, red; the grey ones are those nobody chose
        if (const QColor k(c.color & 0xff, c.color >> 8 & 0xff, c.color >> 16 & 0xff); k.hslSaturation() > 40) t.color = k;
        t.muted = !c.on;
        const Insert mix = inserts.count(c.insert) && c.insert > 0 ? inserts[c.insert] : Insert {};
        const bool shared = sharing[c.insert] > 1;
        t.volume = fader(float(c.level) / FULL * (shared ? 1.f : float(mix.level) / FULL));
        t.pan = std::clamp((float(c.pan) - FULL / 2) / (FULL / 2) + (shared ? 0.f : float(mix.pan) / (FULL / 2)), -1.f, 1.f);
        if (!c.sample.isEmpty()) {
            bool factory = false;
            QString sound = soundAt(c.sample, folder, &factory);
            const QString own = QFileInfo(QString(c.sample).replace(QLatin1Char('\\'), QLatin1Char('/'))).completeBaseName();
            if (sound.isEmpty() && factory) { sound = exchange::similarSound(own); if (!sound.isEmpty()) similar.insert(own); }
            if (sound.isEmpty() && factory && !audio) { replaced.insert(name); exchange::playInstead(t, own); sound.clear(); }
            else {
                if (sound.isEmpty()) { missing.insert(own); sound = QString(c.sample).replace(QLatin1Char('\\'), QLatin1Char('/')); }
                c.sample = sound;
                if (!audio) t.samplePath = sound;
            }
        } else if (c.type == Layer) layers.insert(name);
        else { exchange::playInstead(t, name.isEmpty() ? c.plugin : name); replaced.insert(name); }
    }
    // Channels that go through the same place of the mixer meet on a bus
    for (const auto& [where, count] : sharing) {
        if (count < 2 || !inserts.count(where)) continue;
        const Insert& mix = inserts[where];
        const int bus = p.addTrack(TrackKind::Bus, InstrumentType::Sampler, mix.name.isEmpty() ? QStringLiteral("Insert %1").arg(where) : mix.name).id;
        p.track(bus)->volume = fader(float(mix.level) / FULL);
        p.track(bus)->pan = std::clamp(float(mix.pan) / (FULL / 2), -1.f, 1.f);
        for (auto& [id, c] : channels) if (c.track && c.insert == where) p.track(c.track)->output = bus;
    }

    // ---- Playlist ----
    // Tracks are numbered from the last one, and there are more of them in newer versions
    int last = LAST_TRACK;
    for (const Item& i : items) if (i.track > last) last = 499;
    for (const Item& i : items) {
        const bool muted = i.muted || silentTracks.count(last - i.track + 1);
        if (i.what < PATTERN_BASE) {
            const auto it = channels.find(i.what);
            if (it == channels.end() || !it->second.track) continue;
            Clip clip;
            clip.id = p.newId();
            clip.type = ClipType::Audio;
            clip.track = it->second.track;
            clip.start = i.start;
            clip.length = std::max(1, i.length);
            clip.audioPath = it->second.sample;
            clip.tempoSync = false;
            clip.pitch = float(it->second.cents) / 100.f;
            clip.muted = muted;
            p.clips.push_back(clip);
            continue;
        }
        const auto it = patterns.find(i.what - PATTERN_BASE);
        if (it == patterns.end()) continue;
        PatternIn& x = it->second;
        for (auto& [id, list] : x.notes) {
            const auto c = channels.find(id);
            if (c == channels.end() || !c->second.track || list.empty()) continue;
            if (!x.made.count(id)) {
                auto moved = list;
                for (Note& n : moved) n.key = std::clamp(n.key + 60 - c->second.root, 0, 127);
                x.made[id] = exchange::addPattern(p, std::move(moved), std::max(x.length, bar));
            }
            Clip& clip = exchange::addClip(p, c->second.track, x.made[id], i.start, i.length, i.from);
            clip.name = x.name;
            clip.muted = muted;
        }
    }
    p.markers = markers;
    p.master.volume = fader(inserts.count(0) ? float(inserts[0].level) / FULL : 1.f);

    // ---- What is different ----
    if (!replaced.empty()) tell(QStringLiteral("Instruments of FL Studio cannot play here. Halfstar plays instead of: %1. Choose another sound if you like.").arg(listed(replaced)));
    if (!similar.empty()) tell(QStringLiteral("Sounds that come with FL Studio are replaced by similar ones: %1.").arg(listed(similar)));
    if (!missing.empty()) tell(QStringLiteral("Sounds that were not found: %1. Use File › Find missing sounds to look for them.").arg(listed(missing)));
    if (!layers.empty()) tell(QStringLiteral("Layers play nothing by themselves: %1.").arg(listed(layers)));
    if (!effects.empty()) tell(QStringLiteral("Effects of the mixer are not taken over: %1.").arg(listed(effects)));
    if (!aside.empty()) tell(QStringLiteral("Patterns that are not in the playlist are left out: %1.").arg(listed(aside)));
    if (automations) tell(QStringLiteral("Automation is not taken over (%1 clips).").arg(automations));
    if (arrangements > 1) tell(QStringLiteral("Only the first of the %1 arrangements is opened.").arg(arrangements));
    return true;
}

} // namespace halfstar::flp
