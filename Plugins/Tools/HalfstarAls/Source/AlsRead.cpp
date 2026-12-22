#include "Als.h"
#include "core/Pads.h"

#include <QFile>
#include <QFileInfo>
#include <QXmlStreamReader>
#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <set>

#include <miniz.h>

namespace halfstar::als {

namespace {

// ---------------------------------------------------------------------------
// The file: gzip, then XML
// ---------------------------------------------------------------------------
constexpr qsizetype LARGEST = qsizetype(1) << 30;      // once unpacked

bool unpack(const QByteArray& d, QByteArray& out) {
    if (d.size() < 18 || uint8_t(d[0]) != 0x1f || uint8_t(d[1]) != 0x8b || d[2] != 8) return false;
    // After ten bytes, what the flags announce
    const int flags = uint8_t(d[3]);
    qsizetype at = 10;
    if (flags & 4) at += 2 + (at + 2 <= d.size() ? uint8_t(d[at]) | uint8_t(d[at + 1]) << 8 : 0);
    for (const int text : { 8, 16 }) if (flags & text) { while (at < d.size() && d[at]) ++at; ++at; }
    if (flags & 2) at += 2;
    if (at >= d.size()) return false;
    mz_stream z {};
    if (mz_inflateInit2(&z, -MZ_DEFAULT_WINDOW_BITS) != MZ_OK) return false;
    z.next_in = reinterpret_cast<const unsigned char*>(d.constData() + at);
    z.avail_in = unsigned(d.size() - at);
    QByteArray part(1 << 18, Qt::Uninitialized);
    int state = MZ_OK;
    while (state == MZ_OK && out.size() < LARGEST) {
        z.next_out = reinterpret_cast<unsigned char*>(part.data());
        z.avail_out = unsigned(part.size());
        state = mz_inflate(&z, MZ_NO_FLUSH);
        const qsizetype got = part.size() - qsizetype(z.avail_out);
        out.append(part.constData(), got);
        if (!got && !z.avail_in) break;
    }
    mz_inflateEnd(&z);
    return state == MZ_STREAM_END;
}

struct Node {
    QString tag;
    std::vector<std::pair<QString, QString>> attributes;
    std::vector<std::unique_ptr<Node>> kids;

    QString attribute(const char* name) const {
        for (const auto& [k, v] : attributes) if (k == QLatin1String(name)) return v;
        return {};
    }
    // "Loop/LoopStart"
    const Node* at(const char* path) const {
        const Node* n = this;
        for (const QString& part : QString::fromLatin1(path).split(QLatin1Char('/'))) {
            const Node* next = nullptr;
            for (const auto& k : n->kids) if (k->tag == part) { next = k.get(); break; }
            if (!next) return nullptr;
            n = next;
        }
        return n;
    }
    QString value(const char* path) const { const Node* n = at(path); return n ? n->attribute("Value") : QString(); }
    double number(const char* path, double otherwise = 0) const {
        bool ok = false;
        const double v = value(path).toDouble(&ok);
        return ok && std::isfinite(v) ? v : otherwise;
    }
    bool yes(const char* path) const { return value(path) == QLatin1String("true"); }
    // Every one with this name, at any depth
    void find(const char* name, std::vector<const Node*>& out) const {
        for (const auto& k : kids) { if (k->tag == QLatin1String(name)) out.push_back(k.get()); k->find(name, out); }
    }
    const Node* first(const char* name) const { std::vector<const Node*> l; find(name, l); return l.empty() ? nullptr : l.front(); }
};

double real(const QString& s, double otherwise = 0) { bool ok = false; const double v = s.toDouble(&ok); return ok && std::isfinite(v) ? v : otherwise; }

std::unique_ptr<Node> parse(const QByteArray& xml) {
    QXmlStreamReader in(xml);
    auto root = std::make_unique<Node>();
    std::vector<Node*> open { root.get() };
    while (!in.atEnd()) {
        in.readNext();
        if (in.isStartElement()) {
            auto n = std::make_unique<Node>();
            n->tag = in.name().toString();
            for (const auto& a : in.attributes()) n->attributes.push_back({ a.name().toString(), a.value().toString() });
            Node* raw = n.get();
            open.back()->kids.push_back(std::move(n));
            open.push_back(raw);
            if (open.size() > 400) return nullptr;
        } else if (in.isEndElement() && open.size() > 1) open.pop_back();
    }
    return in.hasError() ? nullptr : std::move(root);
}

// ---------------------------------------------------------------------------
int ticks(double beats) { return int(std::lround(std::clamp(beats, -1e6, 1e6) * PPQ)); }
float faderOf(double gain) { return float(std::clamp(std::sqrt(std::max(0.0, gain) / 1.4125), 0.0, 1.0)); }

// What is heard of a clip: moments of its content, one after the other
struct Piece { double at, from, length; };
std::vector<Piece> pieces(double from, double loopStart, double loopEnd, bool loops, double length) {
    std::vector<Piece> out;
    if (!loops || loopEnd - loopStart < 1.0 / 64) return { { 0, from, length } };
    double at = 0;
    while (at < length - 1e-6 && out.size() < 4096) {
        const double n = std::min(length - at, std::max(1.0 / 64, loopEnd - from));
        out.push_back({ at, from, n });
        at += n;
        from = loopStart;
    }
    return out;
}

QString listed(const std::set<QString>& names) {
    QStringList l(names.begin(), names.end());
    if (l.size() > 6) { const auto more = l.size() - 5; l = l.mid(0, 5); return l.join(QStringLiteral(", ")) + QStringLiteral(" and %1 others").arg(more); }
    return l.join(QStringLiteral(", "));
}

class Reader {
public:
    Reader(Project& project, const QString& projectFolder, QStringList* list) : p(project), folder(projectFolder), notes(list) {}
    bool song(const Node& set, QString* error);

private:
    Project& p;
    QString folder;
    QStringList* notes;
    struct TrackIn { const Node* node; int id; bool audio; };
    std::vector<TrackIn> tracks;
    std::set<QString> replaced, missing, effects;
    int leftOut = 0;

    void tell(const QString& s) { if (notes) *notes << s; }
    QString soundOf(const Node* ref);
    void mixer(const Node& n, int track, const std::vector<int>& returns);
    void devices(const Node& n, int track, bool isReturn);
    void instrument(const Node& device, Track& t, const QString& name);
    void clip(const Node& c, const TrackIn& t, double start, double length);
    void fader(const Node& n, int track, const char* knob, const QString& param, bool pan, double songEnd);
    double lengthOf(const Node& c) const;
    static const Node* clipIn(const Node& slot);
};

QString Reader::soundOf(const Node* ref) {
    const Node* f = ref ? ref->at("FileRef") : nullptr;
    if (!f) return {};
    QString full = f->value("Path"), relative = f->value("RelativePath");
    if (relative.isEmpty()) if (const Node* parts = f->at("RelativePath")) {      // versions before 11 write it in pieces
        for (const auto& k : parts->kids) relative += k->attribute("Dir") + QLatin1Char('/');
        relative += f->value("Name");
    }
    if (relative.isEmpty() && full.isEmpty()) return {};
    QString found = full.isEmpty() ? QString() : exchange::findSound(full, {});
    if (found.isEmpty()) found = exchange::findSound(relative.isEmpty() ? full : relative, folder);
    if (!found.isEmpty()) return found;
    const QString lost = full.isEmpty() ? relative : full;
    missing.insert(QFileInfo(lost).fileName());
    return lost;
}

void Reader::mixer(const Node& n, int track, const std::vector<int>& returns) {
    const Node* m = n.at("DeviceChain/Mixer");
    Track* t = p.track(track);
    if (!m || !t) return;
    t->volume = faderOf(m->number("Volume/Manual", 1));
    t->pan = float(std::clamp(m->number("Pan/Manual"), -1.0, 1.0));
    t->muted = m->value("Speaker/Manual") == QLatin1String("false");
    if (const Node* sends = m->at("Sends"))
        for (size_t i = 0; i < sends->kids.size() && i < returns.size(); ++i)
            if (const double level = sends->kids[i]->number("Send/Manual"); level > 0.0004 && returns[i] != track) t->sends.push_back({ returns[i], float(std::min(level, 1.0)) });
}

void Reader::instrument(const Node& device, Track& t, const QString& name) {
    const auto sampler = [](const Node& d) { const Node* s = d.first("OriginalSimpler"); return s ? s : d.first("MultiSampler"); };
    if (device.tag == QLatin1String("DrumGroupDevice")) {
        // A sound for each key. Halfstar has sixteen pads, from C3 up
        t.type = InstrumentType::DrumPads;
        t.params = defaultValues(instrumentParams(t.type));
        t.padSamples.assign(pads::COUNT, QString());
        std::vector<const Node*> branches;
        device.find("DrumBranch", branches);
        int more = 0;
        for (const Node* b : branches) {
            const int pad = pads::padOf(128 - int(b->number("BranchInfo/ReceivingNote", 0)));
            const Node* s = sampler(*b);
            const Node* ref = s ? s->first("SampleRef") : nullptr;
            const QString label = b->value("Name/EffectiveName");
            if (pad < 0) { ++more; continue; }
            QString sound = ref ? soundOf(ref) : exchange::similarSound(label);
            if (sound.isEmpty()) { ++more; continue; }
            pads::setSound(t, pad, sound);
        }
        if (more) tell(QStringLiteral("%1: %2 sounds of the drum rack could not be put on the sixteen pads.").arg(name).arg(more));
        return;
    }
    const bool own = device.tag == QLatin1String("OriginalSimpler") || device.tag == QLatin1String("MultiSampler");
    if (const Node* s = own ? &device : sampler(device)) if (const Node* part = s->first("MultiSamplePart")) if (const Node* ref = part->at("SampleRef")) {
        t.type = InstrumentType::Sampler;
        t.params = defaultValues(instrumentParams(t.type));
        t.samplePath = soundOf(ref);
        t.params[SamplerP::RootKey] = float(std::clamp(part->number("RootKey", 60), 0.0, 127.0));
        return;
    }
    exchange::playInstead(t, name);
    replaced.insert(name);
}

void Reader::devices(const Node& n, int track, bool isReturn) {
    const Node* list = n.at("DeviceChain/DeviceChain/Devices");
    Track* t = p.track(track);
    if (!t) return;
    static const QStringList instruments { "OriginalSimpler", "MultiSampler", "DrumGroupDevice", "InstrumentGroupDevice", "UltraAnalog", "Operator", "InstrumentVector", "InstrumentImpulse",
                                           "StringStudio", "LoungeLizard", "Collision", "Drift", "InstrumentMeld", "MxDeviceInstrument", "GranulatorIII" };
    bool played = false;
    for (size_t i = 0; list && i < list->kids.size(); ++i) {
        const Node& d = *list->kids[i];
        const bool other = d.tag == QLatin1String("PluginDevice") || d.tag == QLatin1String("AuPluginDevice");
        if (t->isInstrument() && !played && (instruments.contains(d.tag) || (other && i == 0))) { instrument(d, *t, t->name); played = true; continue; }
        const bool on = d.value("On/Manual") != QLatin1String("false");
        const EffectType type = d.tag == QLatin1String("Reverb") ? EffectType::Reverb : d.tag == QLatin1String("Delay") || d.tag == QLatin1String("Echo") ? EffectType::Delay : EffectType::Count;
        if (type != EffectType::Count && !effectParams(type).empty()) {
            // The same kind of effect, with the usual settings of Halfstar and the amount of the set
            EffectSlot fx;
            fx.uid = p.newId();
            fx.type = type;
            fx.bypass = !on;
            fx.params = defaultValues(effectParams(type));
            const auto& infos = effectParams(type);
            for (size_t k = 0; k < infos.size(); ++k)
                if (infos[k].name == QLatin1String("Mix")) fx.params[k] = float(std::clamp(d.number("DryWet/Manual", d.number("MixDirect/Manual", isReturn ? 1 : 0.25)), 0.0, 1.0));
            t->effects.push_back(fx);
            effects.insert(d.tag == QLatin1String("Echo") ? QStringLiteral("Echo (a delay plays instead)") : d.tag + QStringLiteral(" (with other settings)"));
            continue;
        }
        QString label = other ? d.first("PlugName") ? d.first("PlugName")->attribute("Value") : QStringLiteral("a plugin") : d.tag;
        if (!label.isEmpty()) effects.insert(label);
    }
    if (t->isInstrument() && !played) { exchange::playInstead(*t, t->name); if (list && !list->kids.empty()) replaced.insert(t->name); }
}

double Reader::lengthOf(const Node& c) const {
    const double start = c.number("Loop/LoopStart"), end = c.number("Loop/LoopEnd");
    if (c.yes("Loop/LoopOn")) return std::max(0.25, end - start);
    const double heard = end - start - c.number("Loop/StartRelative");
    // Without warping, places in the sound are in seconds
    return std::max(0.25, c.tag == QLatin1String("AudioClip") && !c.yes("IsWarped") ? heard * p.bpm / 60 : heard);
}

void Reader::clip(const Node& c, const TrackIn& t, double start, double length) {
    const bool loops = c.yes("Loop/LoopOn"), muted = c.yes("Disabled");
    const double loopStart = c.number("Loop/LoopStart"), loopEnd = c.number("Loop/LoopEnd");
    const double from = loopStart + c.number("Loop/StartRelative");
    const QString name = c.value("Name");
    if (length <= 0) return;
    if (!t.audio) {
        std::vector<Note> all;
        std::vector<const Node*> keys;
        if (const Node* list = c.at("Notes/KeyTracks")) list->find("KeyTrack", keys);
        for (const Node* k : keys) {
            const int key = std::clamp(int(k->number("MidiKey", 60)), 0, 127);
            const Node* events = k->at("Notes");
            for (size_t i = 0; events && i < events->kids.size(); ++i) {
                const Node& e = *events->kids[i];
                Note n;
                n.start = ticks(real(e.attribute("Time")));
                n.length = std::max(1, ticks(real(e.attribute("Duration"), 0.25)));
                n.key = key;
                n.velocity = float(std::clamp(real(e.attribute("Velocity"), 100) / 127, 0.01, 1.0));
                n.chance = float(std::clamp(real(e.attribute("Probability"), 1), 0.0, 1.0));
                n.mute = e.attribute("IsEnabled") == QLatin1String("false");
                all.push_back(n);
            }
        }
        const auto between = [&](double a, double b) {
            std::vector<Note> l;
            for (Note n : all) if (n.start >= ticks(a) && n.start < ticks(b)) { n.start -= ticks(a); l.push_back(n); }
            return l;
        };
        if (loops && from >= loopStart && from < loopEnd && loopEnd - loopStart >= 1.0 / 32) {
            // A clip of Halfstar repeats its pattern as well
            const int pattern = exchange::addPattern(p, between(loopStart, loopEnd), ticks(loopEnd - loopStart));
            Clip& made = exchange::addClip(p, t.id, pattern, ticks(start), ticks(length), ticks(from - loopStart));
            made.name = name;
            made.muted = muted;
            return;
        }
        for (const Piece& x : pieces(from, loopStart, loopEnd, loops, length)) {
            Clip& made = exchange::addClip(p, t.id, exchange::addPattern(p, between(x.from, x.from + x.length), ticks(x.length)), ticks(start + x.at), ticks(x.length));
            made.name = name;
            made.muted = muted;
        }
        return;
    }
    Clip a;
    a.type = ClipType::Audio;
    a.track = t.id;
    a.name = name;
    a.muted = muted;
    a.audioPath = soundOf(c.at("SampleRef"));
    if (a.audioPath.isEmpty()) return;
    a.gain = float(std::clamp(c.number("SampleVolume", 1), 0.0, 4.0));
    a.pitch = float(std::clamp(c.number("PitchCoarse") + c.number("PitchFine") / 100, -48.0, 48.0));
    a.tempoSync = c.yes("IsWarped");
    double origin = 0;      // the beat of the beginning of the sound
    if (a.tempoSync) {
        std::vector<std::pair<double, double>> marks;       // seconds, beats
        if (const Node* list = c.at("WarpMarkers"))
            for (const auto& k : list->kids) marks.push_back({ real(k->attribute("SecTime")), real(k->attribute("BeatTime")) });
        std::sort(marks.begin(), marks.end());
        marks.erase(std::unique(marks.begin(), marks.end(), [](const auto& x, const auto& y) { return y.first - x.first < 1e-6 || y.second - x.second < 1e-6; }), marks.end());
        if (marks.size() < 2) { a.sourceBpm = p.bpm; origin = marks.empty() ? 0 : marks[0].second - marks[0].first * p.bpm / 60; }
        else {
            const auto pace = [&](size_t i) { return (marks[i + 1].second - marks[i].second) / (marks[i + 1].first - marks[i].first); };     // beats per second
            origin = marks[0].second - marks[0].first * pace(0);
            a.sourceBpm = std::clamp(pace(marks.size() - 2) * 60, 5.0, 2000.0);
            bool even = true;
            for (size_t i = 0; i + 1 < marks.size(); ++i) even &= std::abs(pace(i) * 60 / a.sourceBpm - 1) < 1e-4;
            // The last one only tells the pace after the one before
            if (!even) for (size_t i = 0; i + 1 < marks.size(); ++i)
                if (const int at = ticks(marks[i].second - origin); at > (a.warp.empty() ? 0 : a.warp.back().tick)) a.warp.push_back({ marks[i].first, at });
        }
    }
    const double beats = a.tempoSync ? 1 : p.bpm / 60;      // without warping, places in the sound are in seconds
    for (const Piece& x : pieces((from) * beats - origin, loopStart * beats - origin, loopEnd * beats - origin, loops && a.tempoSync, length)) {
        Clip made = a;
        made.id = p.newId();
        // What comes before the sound is silent
        const double before = std::max(0.0, -x.from);
        if (before >= x.length) continue;
        made.start = std::max(0, ticks(start + x.at + before));
        made.offset = ticks(std::max(0.0, x.from));
        made.length = std::max(1, ticks(x.length - before));
        p.clips.push_back(made);
    }
}

// A fader that moves
void Reader::fader(const Node& n, int track, const char* knob, const QString& param, bool pan, double songEnd) {
    const Node* m = n.at("DeviceChain/Mixer");
    const Node* k = m ? m->at(knob) : nullptr;
    const Node* target = k ? k->at("AutomationTarget") : nullptr;
    const Node* list = n.at("AutomationEnvelopes/Envelopes");
    if (!target || !list) return;
    for (const auto& e : list->kids) {
        if (e->value("EnvelopeTarget/PointeeId") != target->attribute("Id")) continue;
        const Node* events = e->at("Automation/Events");
        std::vector<AutoPoint> points;
        for (size_t i = 0; events && i < events->kids.size(); ++i) {
            const double v = real(events->kids[i]->attribute("Value"));
            const float norm = pan ? float(std::clamp((v + 1) / 2, 0.0, 1.0)) : faderOf(v);
            const int at = std::max(0, ticks(real(events->kids[i]->attribute("Time"))));
            if (!points.empty() && points.back().tick == at && at == 0) points.back().value = norm; else points.push_back({ at, norm });
        }
        if (points.size() < 2) return;
        Clip c;
        c.id = p.newId();
        c.type = ClipType::Automation;
        c.track = track;
        c.paramId = param;
        c.points = points;
        c.length = std::max({ PPQ, ticks(songEnd), points.back().tick });
        p.clips.push_back(c);
        if (Track* t = p.track(track)) t->automation << param;
        --leftOut;
        return;
    }
}

const Node* Reader::clipIn(const Node& slot) {
    const Node* v = slot.at("ClipSlot/Value");
    return v && !v->kids.empty() ? v->kids.front().get() : nullptr;
}

bool Reader::song(const Node& set, QString* error) {
    const Node* list = set.at("Tracks");
    const Node* main = set.at("MainTrack") ? set.at("MainTrack") : set.at("MasterTrack");
    if (!list || !main) { if (error) *error = QStringLiteral("There are no tracks in this set."); return false; }

    // ---- Tempo and time signature ----
    const Node* tempo = main->at("DeviceChain/Mixer/Tempo");
    if (tempo) p.bpm = std::clamp(tempo->number("Manual", 120), 20.0, 400.0);
    int signature = int(main->number("DeviceChain/Mixer/TimeSignature/Manual", 201)), signatures = 1;
    struct Point { double time, bpm; };
    std::vector<Point> curve;
    if (const Node* all = main->at("AutomationEnvelopes/Envelopes")) for (const auto& e : all->kids) {
        const QString id = e->value("EnvelopeTarget/PointeeId");
        const Node* events = e->at("Automation/Events");
        if (!events || events->kids.empty()) continue;
        const Node* meter = main->at("DeviceChain/Mixer/TimeSignature/AutomationTarget");
        if (tempo && tempo->at("AutomationTarget") && tempo->at("AutomationTarget")->attribute("Id") == id)
            for (const auto& k : events->kids) curve.push_back({ real(k->attribute("Time")), std::clamp(real(k->attribute("Value"), p.bpm), 20.0, 400.0) });
        else if (meter && meter->attribute("Id") == id) { signature = int(real(events->kids.front()->attribute("Value"), 201)); signatures = int(events->kids.size()); }
    }
    if (const TimeSignature m = signatureOf(signature); m.valid()) p.meter = m;
    else tell(QStringLiteral("The song counts in %1/%2, which Halfstar does not know: its bars are in 4/4.").arg(m.beats).arg(m.unit));
    if (curve.size() == 1) p.bpm = curve[0].bpm;
    for (size_t i = 0; curve.size() > 1 && i < curve.size(); ++i) {
        const bool more = i + 1 < curve.size();
        const bool glide = more && std::abs(curve[i + 1].bpm - curve[i].bpm) > 1e-6 && curve[i + 1].time > curve[i].time + 1e-6;
        if (curve[i].time <= 0) { p.bpm = more && curve[i].time < -1000 ? curve[i + 1].bpm : curve[i].bpm; if (curve[i].time < 0) continue; }
        if (more && curve[i + 1].time <= curve[i].time + 1e-6) continue;       // two at the same place: a jump to the second one
        p.tempos.push_back({ ticks(curve[i].time), curve[i].bpm, glide });
    }

    // ---- Tracks. Returns first: the others send to them; they are put at the end ----
    std::vector<const Node*> returned;
    std::map<QString, int> groupIds;
    for (const auto& n : list->kids) if (n->tag == QLatin1String("ReturnTrack")) returned.push_back(n.get());
    const auto nameOf = [](const Node& n) { const QString s = n.value("Name/EffectiveName").trimmed(); return s.isEmpty() ? QStringLiteral("Track") : s; };
    std::vector<std::pair<const Node*, int>> made;
    for (const auto& n : list->kids) {
        const bool group = n->tag == QLatin1String("GroupTrack"), audio = n->tag == QLatin1String("AudioTrack"), midi = n->tag == QLatin1String("MidiTrack");
        if (!group && !audio && !midi) continue;
        Track& t = p.addTrack(group ? TrackKind::Bus : audio ? TrackKind::Audio : TrackKind::Instrument, midi ? InstrumentType::Synth : InstrumentType::Sampler, nameOf(*n));
        t.group = group;
        t.color = Project::paletteColor(std::max(0, int(n->number("Color"))));
        if (const auto it = groupIds.find(n->value("TrackGroupId")); it != groupIds.end()) t.output = it->second;
        if (group) groupIds[n->attribute("Id")] = t.id;
        else tracks.push_back({ n.get(), t.id, audio });
        made.push_back({ n.get(), t.id });
    }
    std::vector<int> returns;
    for (const Node* n : returned) { returns.push_back(p.addTrack(TrackKind::Bus, InstrumentType::Sampler, nameOf(*n)).id); made.push_back({ n, returns.back() }); }
    if (tracks.empty()) { if (error) *error = QStringLiteral("There are no tracks in this set."); return false; }
    for (const auto& [n, id] : made) { mixer(*n, id, returns); devices(*n, id, n->tag == QLatin1String("ReturnTrack")); }
    p.master.volume = std::clamp(faderOf(main->number("DeviceChain/Mixer/Volume/Manual", 1)), 0.f, 1.f);

    // ---- Clips of the Arrangement ----
    const auto arranged = [](const Node& n) {
        const Node* e = n.at("DeviceChain/MainSequencer/ClipTimeable/ArrangerAutomation/Events");
        return e ? e : n.at("DeviceChain/MainSequencer/Sample/ArrangerAutomation/Events");
    };
    double end = 0;
    int fromGrid = 0;
    for (const auto& t : tracks) if (const Node* events = arranged(*t.node)) for (const auto& c : events->kids) {
        const double start = c->number("CurrentStart", real(c->attribute("Time")));
        const double length = c->number("CurrentEnd") - start;
        clip(*c, t, start, length);
        end = std::max(end, start + length);
    }
    if (const Node* locators = set.at("Locators/Locators")) for (const auto& l : locators->kids)
        if (const QString name = l->value("Name").trimmed(); !name.isEmpty()) p.markers.push_back({ std::max(0, ticks(l->number("Time"))), name });
    for (const auto& t : tracks) if (const Node* grid = t.node->at("DeviceChain/MainSequencer/ClipSlotList")) for (const auto& s : grid->kids) fromGrid += clipIn(*s) != nullptr;

    // ---- Only a grid: its scenes, one after the other ----
    if (end <= 0 && fromGrid) {
        const Node* scenes = set.at("Scenes");
        const double bar = double(p.meter.barTicks()) / PPQ;
        size_t rows = 0;
        for (const auto& t : tracks) if (const Node* s = t.node->at("DeviceChain/MainSequencer/ClipSlotList")) rows = std::max(rows, s->kids.size());
        double at = 0, now = p.bpm;
        for (size_t r = 0; r < rows; ++r) {
            const Node* scene = scenes && r < scenes->kids.size() ? scenes->kids[r].get() : nullptr;
            std::vector<std::pair<const Node*, const TrackIn*>> row;
            for (const auto& t : tracks) if (const Node* s = t.node->at("DeviceChain/MainSequencer/ClipSlotList"); s && r < s->kids.size()) if (const Node* c = clipIn(*s->kids[r])) row.push_back({ c, &t });
            if (row.empty()) continue;
            if (scene && scene->yes("IsTempoEnabled")) now = std::clamp(scene->number("Tempo", now), 20.0, 400.0);
            if (scene && scene->yes("IsTimeSignatureEnabled") && int(scene->number("TimeSignatureId", signature)) != signature) ++signatures;
            if (at <= 0) p.bpm = now;
            else if (std::abs(p.tempoAt(ticks(at)) - now) > 1e-6) p.tempos.push_back({ ticks(at), now, false });
            double length = 0;
            for (const auto& [c, t] : row) length = std::max(length, lengthOf(*c));
            length = std::ceil(length / bar - 1e-6) * bar;
            for (const auto& [c, t] : row) clip(*c, *t, at, c->yes("Loop/LoopOn") ? length : std::min(length, lengthOf(*c)));
            if (const QString name = scene ? scene->value("Name").trimmed() : QString(); !name.isEmpty()) p.markers.push_back({ ticks(at), name });
            at += length;
        }
        end = at;
        tell(QStringLiteral("The Arrangement of this set is empty: its scenes are placed one after the other. Move them as you like, or launch the clips in the Live tab."));
    } else if (fromGrid) tell(QStringLiteral("%1 clips of the Session view are not opened: the song is the one of the Arrangement.").arg(fromGrid));
    if (signatures > 1) tell(QStringLiteral("The time signature changes on the way. Halfstar keeps the first one, %1: later bars may not fall on the bars of the ruler.").arg(p.meter.name()));

    // ---- What moves ----
    for (const auto& [n, id] : made) {
        if (const Node* envelopes = n->at("AutomationEnvelopes/Envelopes")) leftOut += int(envelopes->kids.size());
        fader(*n, id, "Volume", QStringLiteral("tr/%1/vol").arg(id), false, end);
        fader(*n, id, "Pan", QStringLiteral("tr/%1/pan").arg(id), true, end);
    }
    if (!replaced.empty()) tell(QStringLiteral("Instruments of the set cannot play here. Halfstar plays instead on: %1. Choose another sound if you like.").arg(listed(replaced)));
    if (!missing.empty()) tell(QStringLiteral("Sounds that were not found: %1. Use File › Find missing sounds to look for them.").arg(listed(missing)));
    if (!effects.empty()) tell(QStringLiteral("Effects that are not taken over, or not as they were: %1.").arg(listed(effects)));
    if (leftOut > 0) tell(QStringLiteral("Automation of instruments and effects is not taken over (%1 curves); volume, pan and tempo are.").arg(leftOut));
    return true;
}

} // namespace

bool read(const QString& path, Project& p, QStringList* notes, QString* error) {
    const auto refuse = [&](const QString& why) { if (error) *error = why; return false; };
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return refuse(QStringLiteral("The file could not be opened."));
    const QByteArray d = f.readAll();
    QByteArray xml;
    if (d.startsWith("<?xml")) xml = d;
    else if (!unpack(d, xml)) return refuse(QStringLiteral("This is not an Ableton Live set, or it is damaged."));
    const auto root = parse(xml);
    const Node* set = root ? root->at("Ableton/LiveSet") : nullptr;
    if (!set) return refuse(QStringLiteral("This is not an Ableton Live set, or it is damaged."));
    return Reader(p, QFileInfo(path).absolutePath(), notes).song(*set, error);
}

} // namespace halfstar::als
