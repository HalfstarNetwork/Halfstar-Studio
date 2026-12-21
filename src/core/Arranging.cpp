#include "Arranging.h"
#include "App.h"
#include "PluginManager.h"

#include <QFileInfo>
#include <algorithm>
#include <climits>
#include <cmath>
#include <map>

namespace halfstar::arranging {

// ---------------------------------------------------------------------------
// Sections
// ---------------------------------------------------------------------------
QStringList sectionNames() {
    return { "Intro", "Verse", "Pre-chorus", "Chorus", "Build-up", "Drop", "Bridge", "Breakdown", "Outro" };
}

QColor sectionColor(const QString& name) {
    const int i = int(sectionNames().indexOf(name.section(QLatin1Char(' '), 0, 0)));
    const int hue = i >= 0 ? (i * 47 + 205) % 360 : int(qHash(name) % 360);
    return QColor::fromHsv(hue, 120, 200);
}

SectionRange sectionAt(const Project& p, int tick) {
    SectionRange r;
    for (int i = 0; i < int(p.markers.size()); ++i)
        if (p.markers[size_t(i)].tick <= tick) { r.index = i; r.start = p.markers[size_t(i)].tick; }
    if (r.index < 0) return r;
    r.end = r.index + 1 < int(p.markers.size()) ? p.markers[size_t(r.index + 1)].tick
                                               : std::max(p.songLengthTicks(), r.start + TICKS_PER_BAR);
    return r;
}

// ---------------------------------------------------------------------------
// Time ranges
// ---------------------------------------------------------------------------
void splitAt(Project& p, int tick) {
    const size_t count = p.clips.size();
    for (size_t i = 0; i < count; ++i) {
        if (tick <= p.clips[i].start || tick >= p.clips[i].start + p.clips[i].length) continue;
        Clip right = p.clips[i];
        Clip& left = p.clips[i];
        const int cut = tick - left.start;
        right.id = p.newId();
        right.start = tick;
        right.length = left.length - cut;
        right.offset = left.offset + cut;
        if (left.type == ClipType::Automation) {
            // each side keeps its own points
            std::vector<AutoPoint> l, r;
            for (const auto& pt : left.points) (pt.tick < left.offset + cut ? l : r).push_back(pt);
            left.points = l;
            right.points = r;
        }
        p.clips.push_back(right);
    }
}

static void shiftFrom(Project& p, int tick, int delta) {
    for (auto& c : p.clips) if (c.start >= tick) c.start = std::max(0, c.start + delta);
    for (auto& m : p.markers) if (m.tick >= tick) m.tick = std::max(0, m.tick + delta);
}

void insertTime(Project& p, int tick, int length) {
    splitAt(p, tick);
    shiftFrom(p, tick, length);
    ++p.structureVersion;
}

void removeTime(Project& p, int start, int end) {
    if (end <= start) return;
    splitAt(p, start);
    splitAt(p, end);
    std::erase_if(p.clips, [&](const Clip& c) { return c.start >= start && c.start < end; });
    std::erase_if(p.markers, [&](const Marker& m) { return m.tick >= start && m.tick < end; });
    shiftFrom(p, end, start - end);
    p.removeUnusedPatterns();
    ++p.structureVersion;
}

void duplicateTime(Project& p, int start, int end) {
    if (end <= start) return;
    const int length = end - start;
    insertTime(p, end, length);
    splitAt(p, start);
    std::vector<int> ids;
    for (const auto& c : p.clips) if (c.start >= start && c.start < end) ids.push_back(c.id);
    for (const int id : ids) p.duplicateClip(id, p.clip(id)->start + length, true);
    std::vector<Marker> copies;
    for (const auto& m : p.markers) if (m.tick >= start && m.tick < end) copies.push_back({ m.tick + length, m.name });
    p.markers.insert(p.markers.end(), copies.begin(), copies.end());
    p.sortMarkers();
    ++p.structureVersion;
}

// ---------------------------------------------------------------------------
// Notes next to a clip
// ---------------------------------------------------------------------------
std::vector<Note> notesAround(const Project& p, const Clip& clip, bool melodicOnly) {
    std::vector<Note> out;
    const Pattern* own = p.pattern(clip.patternId);
    const int span = std::min(clip.length, own ? std::max(own->length, TICKS_PER_BAR) : clip.length);
    const int from = clip.start, to = clip.start + span;
    for (const auto& c : p.clips) {
        if (c.type != ClipType::Notes || c.track == clip.track || c.start >= to || c.start + c.length <= from) continue;
        const Track* t = p.track(c.track);
        const Pattern* pat = p.pattern(c.patternId);
        if (!t || !pat || pat->notes.empty()) continue;
        if (melodicOnly && t->type == InstrumentType::Sampler) {
            const int key = pat->notes.front().key;
            if (std::all_of(pat->notes.begin(), pat->notes.end(), [key](const Note& n) { return n.key == key; })) continue;
        }
        const int plen = std::max(TICKS_PER_STEP, pat->length);
        for (int rep = c.offset / plen; c.start - c.offset + rep * plen < std::min(to, c.start + c.length); ++rep)
            for (Note n : pat->notes) {
                const int at = c.start - c.offset + rep * plen + n.start;
                if (n.start >= plen || at < c.start || at >= c.start + c.length || at >= to || at + n.length <= from) continue;
                n.start = at - clip.start + clip.offset;
                out.push_back(n);
            }
    }
    return out;
}

// ---------------------------------------------------------------------------
// Grooves
// ---------------------------------------------------------------------------
QString drumRole(const Track& t) {
    if (!t.isInstrument() || t.type != InstrumentType::Sampler) return {};
    static const QList<std::pair<QString, QString>> words = {
        { "open hat", "openhat" }, { "openhat", "openhat" }, { "hat", "hat" }, { "kick", "kick" }, { "clap", "clap" }, { "snap", "clap" },
        { "snare", "snare" }, { "rim", "rim" }, { "shaker", "shaker" }, { "tambourine", "shaker" }, { "log drum", "bass" },
        { "perc", "perc" }, { "conga", "perc" }, { "bongo", "perc" }, { "cowbell", "perc" }, { "tom", "perc" }, { "woodblock", "perc" },
        { "metal", "perc" }, { "squeak", "perc" } };
    const QString name = t.name.toLower();
    for (const auto& [word, role] : words) if (name.contains(word)) return role;
    return {};
}

static QString soundPath(const GrooveRow& row) {
    const auto* lib = PluginManager::instance().find(row.library);
    if (!lib || !lib->enabled) return {};
    const QString path = lib->contentDir(QStringLiteral("Sounds/") + row.file);
    return QFileInfo::exists(path) ? path : QString();
}

static void writeSteps(Pattern& pat, const QString& text, float swing) {
    QString steps = text;
    steps.remove(QLatin1Char(' '));
    pat.notes.clear();
    pat.swing = swing;
    if (steps.isEmpty()) return;
    for (int s = 0; s * TICKS_PER_STEP < pat.length; ++s) {
        const QChar c = steps[s % steps.size()];
        Note n;
        n.start = s * TICKS_PER_STEP;
        n.length = TICKS_PER_STEP;
        if (c == QLatin1Char('X')) n.velocity = 0.95f;
        else if (c == QLatin1Char('x')) n.velocity = 0.75f;
        else if (c == QLatin1Char('o')) n.velocity = 0.4f;
        else if (c.isDigit() && c != QLatin1Char('0')) { n.velocity = 0.75f; n.roll = c.digitValue(); }
        else continue;
        pat.notes.push_back(n);
    }
}

void applyGroove(const Groove& groove, const GrooveOptions& options) {
    auto& a = App::get();
    std::vector<std::pair<int, const GrooveRow*>> targets; // track, row
    std::vector<int> silent;                               // drum rows the groove does not use
    {
        auto g = a.project().lock();
        Project& p = a.project();
        if (options.setTempo) p.bpm = groove.bpm;
        std::map<QString, int> byRole;
        for (const auto& t : p.tracks) if (const QString role = drumRole(t); !role.isEmpty()) byRole.try_emplace(role, t.id);
        for (const auto& row : groove.rows) {
            const auto it = byRole.find(row.role);
            if (it != byRole.end()) {
                targets.push_back({ it->second, &row });
                byRole.erase(it);
                if (options.useSounds)
                    if (const QString path = soundPath(row); !path.isEmpty())
                        if (Track* t = p.track(targets.back().first)) t->samplePath = path;
                continue;
            }
            Track& t = p.addTrack(TrackKind::Instrument, InstrumentType::Sampler, row.track);
            t.samplePath = soundPath(row);
            t.volume = row.volume;
            t.params[SamplerP::CutItself] = row.cutItself ? 1.f : 0.f;
            targets.push_back({ t.id, &row });
        }
        for (const auto& [role, id] : byRole) silent.push_back(id);
        ++p.structureVersion;
    }
    for (const auto& [track, row] : targets) {
        const int clipId = a.clipForSection(track, true);
        auto g = a.project().lock();
        const Clip* c = a.project().clip(clipId);
        if (Pattern* pat = c ? a.project().pattern(c->patternId) : nullptr) {
            // a one-bar pattern cannot hold a two-bar groove
            pat->length = std::max(pat->length, std::min(2 * TICKS_PER_BAR, c->length));
            writeSteps(*pat, row->steps, groove.swing);
        }
    }
    {
        auto g = a.project().lock();
        for (const int id : silent)
            if (const Clip* c = a.project().noteClipAt(id, a.project().loopStart))
                if (Pattern* pat = a.project().pattern(c->patternId)) pat->notes.clear();
    }
    a.notifyChanged(true);
    emit a.notesChanged(0);
    a.commit(QStringLiteral("Groove: %1 %2").arg(groove.style, groove.name));
}

} // namespace halfstar::arranging
