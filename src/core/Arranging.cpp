#include "Arranging.h"
#include "Pads.h"
#include "Turns.h"
#include "Sampling.h"
#include "ClipEditing.h"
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
    return QColor::fromHsv(hue, 105, 190);
}

SectionRange sectionAt(const Project& p, int tick) {
    SectionRange r;
    for (int i = 0; i < int(p.markers.size()); ++i)
        if (p.markers[size_t(i)].tick <= tick) { r.index = i; r.start = p.markers[size_t(i)].tick; }
    if (r.index < 0) return r;
    r.end = r.index + 1 < int(p.markers.size()) ? p.markers[size_t(r.index + 1)].tick
                                               : std::max(p.songLengthTicks(), r.start + p.meter.barTicks());
    return r;
}

// ---------------------------------------------------------------------------
// Time ranges
// ---------------------------------------------------------------------------
void splitAt(Project& p, int tick) {
    std::vector<int> ids;
    for (const auto& c : p.clips) ids.push_back(c.id);
    for (const int id : ids) clips::split(p, id, tick);
}

static void shiftFrom(Project& p, int tick, int delta) {
    for (auto& c : p.clips) if (c.start >= tick) c.start = std::max(0, c.start + delta);
    for (auto& m : p.markers) if (m.tick >= tick) m.tick = std::max(0, m.tick + delta);
    for (auto& t : p.tempos) if (t.tick >= tick) t.tick = std::max(0, t.tick + delta);
    for (auto& l : p.lyrics) if (l.tick >= tick) l.tick = std::max(0, l.tick + delta);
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
    // A section that is only cut short keeps its name, on what is left of it
    const bool named = std::any_of(p.markers.begin(), p.markers.end(), [&](const Marker& m) { return m.tick == end; });
    if (!named && end < p.songLengthTicks())
        for (auto m = p.markers.rbegin(); m != p.markers.rend(); ++m)
            if (m->tick >= start && m->tick < end) { m->tick = end; break; }
    p.sortMarkers();
    std::erase_if(p.markers, [&](const Marker& m) { return m.tick >= start && m.tick < end; });
    // The words that were sung there are not lost: they only wait for another place
    for (LyricLine& l : p.lyrics) if (l.tick >= start && l.tick < end) l.tick = -1;
    // What follows keeps its tempo
    const auto inside = [&](const TempoPoint& t) { return t.tick >= start && t.tick < end; };
    if (std::any_of(p.tempos.begin(), p.tempos.end(), inside)) {
        TempoPoint last = *std::find_if(p.tempos.rbegin(), p.tempos.rend(), inside);
        const bool next = std::any_of(p.tempos.begin(), p.tempos.end(), [&](const TempoPoint& t) { return t.tick == end; });
        last.bpm = p.tempoAt(end);
        last.tick = end;
        std::erase_if(p.tempos, inside);
        if (!next) p.addTempo(last);
    }
    shiftFrom(p, end, start - end);
    p.removeUnusedPatterns();
    ++p.structureVersion;
}

void duplicateTime(Project& p, int start, int end) {
    if (end <= start) return;
    const int length = end - start;
    const double tempo = p.tempoAt(start);
    std::vector<TempoPoint> tempos;
    for (const auto& t : p.tempos) if (t.tick >= start && t.tick < end) tempos.push_back({ t.tick + length, t.bpm, t.glide });
    if (!tempos.empty() && tempos.front().tick != end) tempos.insert(tempos.begin(), { end, tempo, false });
    insertTime(p, end, length);
    for (const auto& t : tempos) p.addTempo(t);
    splitAt(p, start);
    std::vector<int> ids;
    for (const auto& c : p.clips) if (c.start >= start && c.start < end) ids.push_back(c.id);
    for (const int id : ids) p.duplicateClip(id, p.clip(id)->start + length, true);
    std::vector<Marker> copies;
    for (const auto& m : p.markers) if (m.tick >= start && m.tick < end) copies.push_back({ m.tick + length, m.name });
    p.markers.insert(p.markers.end(), copies.begin(), copies.end());
    p.sortMarkers();
    // Its words are sung again, written after those of the first time
    const auto sungHere = [&](const LyricLine& l) { return l.tick >= start && l.tick < end; };
    auto first = std::find_if(p.lyrics.begin(), p.lyrics.end(), sungHere);
    if (first != p.lyrics.end()) {
        const auto last = std::find_if(p.lyrics.rbegin(), p.lyrics.rend(), sungHere).base();
        if (first != p.lyrics.begin() && std::prev(first)->heading()) --first;
        std::vector<LyricLine> again(first, last);
        for (LyricLine& l : again) { l.id = p.newId(); if (l.tick >= 0) l.tick = sungHere(l) ? l.tick + length : -1; }
        if (!again.back().text.isEmpty()) again.insert(again.begin(), { p.newId(), -1, {} });
        p.lyrics.insert(last, again.begin(), again.end());
    }
    ++p.structureVersion;
}

// ---------------------------------------------------------------------------
// Notes next to a clip
// ---------------------------------------------------------------------------
std::vector<Note> notesAround(const Project& p, const Clip& clip, bool melodicOnly) {
    std::vector<Note> out;
    const Pattern* own = p.pattern(clip.patternId);
    const int span = std::min(clip.length, own ? std::max(own->length, p.meter.barTicks()) : clip.length);
    const int from = clip.start, to = clip.start + span;
    for (const auto& c : p.clips) {
        if (c.type != ClipType::Notes || c.track == clip.track || c.start >= to || c.start + c.length <= from) continue;
        const Track* t = p.track(c.track);
        const Pattern* pat = p.pattern(c.patternId);
        if (!t || !pat || pat->notes.empty()) continue;
        if (melodicOnly && pads::is(*t)) continue;
        if (melodicOnly && t->type == InstrumentType::Sampler) {
            const int key = pat->notes.front().key;
            if (std::all_of(pat->notes.begin(), pat->notes.end(), [key](const Note& n) { return n.key == key; })) continue;
        }
        const int plen = std::max(TICKS_PER_STEP, pat->length);
        for (int rep = c.offset / plen; c.start - c.offset + rep * plen < std::min(to, c.start + c.length); ++rep)
            for (Note n : pat->notes) {
                const int at = c.start - c.offset + rep * plen + n.start;
                if (n.mute || n.start >= plen || at < c.start || at >= c.start + c.length || at >= to || at + n.length <= from) continue;
                n.start = at - clip.start + clip.offset;
                out.push_back(n);
            }
    }
    return out;
}

std::vector<noteedits::ChordSpan> songChords(const Project& p) {
    const int bar = p.meter.barTicks(), bars = std::max(1, p.songLengthTicks() / bar);
    std::vector<Note> all, best;
    int most = 0;
    for (const Track& t : p.tracks) {
        if (!t.isInstrument() || t.muted || !drumRole(t).isEmpty() || pads::is(t)) continue;
        auto notes = songNotes(p, t.id);
        int covered = 0;
        for (const auto& c : noteedits::harmony(notes, bars, bar)) covered += c.end - c.start;
        all.insert(all.end(), notes.begin(), notes.end());
        if (covered > most) { most = covered; best = std::move(notes); }
    }
    return noteedits::harmony(most >= bar ? best : all, bars, bar);
}

std::vector<Note> songNotes(const Project& p, int track) {
    std::vector<Note> out;
    for (const Clip& c : p.clips) {
        const Pattern* pat = c.type == ClipType::Notes && c.track == track && !c.muted ? p.pattern(c.patternId) : nullptr;
        if (!pat) continue;
        const int period = std::max(TICKS_PER_STEP, pat->length), end = c.start + c.length;
        const int swing = int(std::lround(pat->swing * TICKS_PER_STEP * 0.66));
        const bool waits = std::any_of(pat->notes.begin(), pat->notes.end(), [](const Note& n) { return n.every != 1; });
        int time = waits ? turns::timesBefore(p, c, 0, 0) : 0;
        for (int rep = c.start - c.offset; rep < end; rep += period, ++time)
            for (Note n : pat->notes) {
                if (n.mute || n.start >= period || !turns::plays(n, time)) continue;
                const int late = n.start % (2 * TICKS_PER_STEP) == TICKS_PER_STEP ? swing : 0, at = rep + n.start + late;
                if (at < c.start || at >= end) continue;
                n.length = std::max(1, std::min(rep + std::min(n.start + n.length, period), end) - at);
                n.start = at;
                n.key = std::clamp(n.key + c.transpose, 0, 127);
                turns::set(n, { 1, 1 });
                out.push_back(n);
            }
    }
    std::stable_sort(out.begin(), out.end(), [](const Note& a, const Note& b) { return a.start < b.start; });
    return out;
}

// ---------------------------------------------------------------------------
// Grooves
// ---------------------------------------------------------------------------
QString drumRole(const Track& t) {
    if (!t.isInstrument()) return {};
    if (t.type == InstrumentType::Sampler) return pads::role(t.name);
    // A synth of drums says which one it plays in its first setting (Halfstar Drum)
    const auto& infos = instrumentParams(t.type);
    if (infos.empty() || infos[0].name != QStringLiteral("Drum") || infos[0].kind != ParamKind::Choice || t.params.empty()) return {};
    return pads::role(infos[0].choices.value(int(std::lround(t.params[0]))));
}

QString groovePath(const GrooveRow& row) {
    const auto* lib = PluginManager::instance().find(row.library);
    if (!lib || !lib->enabled) return {};
    const QString path = lib->contentDir(QStringLiteral("Sounds/") + row.file);
    return QFileInfo::exists(path) ? path : QString();
}

void writeSteps(Pattern& pat, const QString& text, float swing, int barTicks) {
    QString steps = text;
    steps.remove(QLatin1Char(' '));
    pat.notes.clear();
    pat.swing = swing;
    if (steps.isEmpty()) return;
    const int bar = std::max(1, barTicks / TICKS_PER_STEP);
    for (int s = 0; s * TICKS_PER_STEP < pat.length; ++s) {
        // Each bar begins as those of the groove do, which are in 4/4: some steps are left out, or heard twice
        const QChar c = steps[(s / bar * 16 + s % bar % 16) % steps.size()];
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

// On drum pads: every row of the groove goes to the pad that plays its role, or brings its sound
static bool grooveOnPads(const Groove& groove, const GrooveOptions& options) {
    auto& a = App::get();
    const int track = a.selectedTrack();
    { auto g = a.project().lock(); const Track* t = a.project().track(track); if (!t || !pads::is(*t)) return false; }
    const int clipId = a.clipForSection(track, true);
    {
        auto g = a.project().lock();
        Project& p = a.project();
        Track* t = p.track(track);
        const Clip* c = p.clip(clipId);
        Pattern* pat = c ? p.pattern(c->patternId) : nullptr;
        if (!t || !pat) return false;
        if (options.setTempo) p.bpm = groove.bpm;
        pat->length = std::max(pat->length, std::min(2 * p.meter.barTicks(), c->length));
        pat->notes.clear();
        for (const auto& row : groove.rows) {
            int pad = pads::padFor(*t, row.role);
            const QString path = groovePath(row);
            if ((pad < 0 || options.useSounds) && !path.isEmpty()) {
                if (pad < 0) pad = pads::firstFree(*t);
                if (pad >= 0 && pads::path(*t, pad) != path) pads::setSound(*t, pad, path);
            }
            if (pad < 0) continue;      // no room left
            Pattern steps;
            steps.length = pat->length;
            writeSteps(steps, row.steps, groove.swing, p.meter.barTicks());
            for (Note n : steps.notes) { n.key = pads::keyOf(pad); pat->notes.push_back(n); }
        }
        pat->swing = groove.swing;
        ++p.structureVersion;
    }
    a.notifyChanged(true);
    emit a.notesChanged(0);
    a.commit(QStringLiteral("Groove: %1 %2").arg(groove.style, groove.name));
    return true;
}

void applyGroove(const Groove& groove, const GrooveOptions& options) {
    if (grooveOnPads(groove, options)) return;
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
                    if (const QString path = groovePath(row); !path.isEmpty())
                        if (Track* t = p.track(targets.back().first); t && t->type == InstrumentType::Sampler && t->samplePath != path) sampling::setSound(*t, path);
                continue;
            }
            Track& t = p.addTrack(TrackKind::Instrument, InstrumentType::Sampler, row.track);
            t.samplePath = groovePath(row);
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
            pat->length = std::max(pat->length, std::min(2 * a.project().meter.barTicks(), c->length));
            writeSteps(*pat, row->steps, groove.swing, a.project().meter.barTicks());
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
