#include "SongForm.h"
#include "core/Arranging.h"
#include "core/Automation.h"
#include "core/Pads.h"
#include "core/Section.h"
#include "core/StepTools.h"

#include <QFileInfo>
#include <algorithm>
#include <cmath>
#include <map>

namespace halfstar::songform {

QString partName(Part part) {
    static const char* names[] = { "Kick", "Snare", "Hi-hat", "Percussion", "Drums", "Bass", "Chords", "Lead", "Voice" };
    return QLatin1String(names[int(part)]);
}

static QChar letter(Part part) { return QLatin1Char("KSHPDBCLV"[int(part)]); }

const std::vector<Form>& forms() {
    static const std::vector<Form> all = {
        { "beat", "Beat", "Hip-hop, trap, drill: the chorus comes early, and the verses leave room for a voice",
          { { "Intro", 8, "Cl" }, { "Chorus", 8, "*", true }, { "Verse", 16, "KSHDBCVp" }, { "Chorus", 8, "*", true },
            { "Verse", 16, "KSHPDBCVl" }, { "Bridge", 8, "CLVh" }, { "Chorus", 16, "*", true }, { "Outro", 8, "CHl" } } },
        { "song", "Song", "Pop, R&B, afrobeats: verses that climb to a chorus, and a bridge before the last one",
          { { "Intro", 4, "CL" }, { "Verse", 16, "KHBCVs" }, { "Pre-chorus", 8, "HPCVLb" }, { "Chorus", 16, "*", true },
            { "Verse", 16, "KSHDBCVp" }, { "Pre-chorus", 8, "HPCVLb" }, { "Chorus", 16, "*", true }, { "Bridge", 8, "CVl" },
            { "Chorus", 16, "*", true }, { "Outro", 4, "CL" } } },
        { "club", "Club", "House, techno, drum & bass: tracks come in one after the other, for the DJ and for the dancers",
          { { "Intro", 16, "KDhp" }, { "Verse", 16, "KSHPDBc" }, { "Breakdown", 16, "CVl" }, { "Build-up", 8, "CLHVs" },
            { "Drop", 32, "*", true }, { "Breakdown", 16, "CLV" }, { "Build-up", 8, "CLHVs" }, { "Drop", 32, "*", true },
            { "Outro", 16, "KHPD" } } },
        { "calm", "Calm", "Lo-fi, ambient: few changes, and nothing sudden",
          { { "Intro", 8, "Cl" }, { "Verse", 16, "KSHDBCVp" }, { "Chorus", 16, "*" }, { "Bridge", 8, "CLP" }, { "Chorus", 16, "*" },
            { "Outro", 8, "Cl" } } },
        { "short", "Short video", "About half a minute: the best part comes first",
          { { "Chorus", 8, "*" }, { "Verse", 4, "HCVB" }, { "Chorus", 8, "*", true } } },
    };
    return all;
}

int Plan::bars() const {
    int n = 0;
    for (const Section& s : sections) n += s.bars;
    return n;
}

// ---------------------------------------------------------------------------
// Tracks
// ---------------------------------------------------------------------------
static bool inLoop(const Project& p, const Clip& c) {
    return c.start < p.loopStart + section::length(p) && c.start + c.length > p.loopStart;
}

static bool heard(const Project& p, const Clip& c) {
    if (c.muted || c.type == ClipType::Automation || !inLoop(p, c)) return false;
    const Pattern* pat = c.type == ClipType::Notes ? p.pattern(c.patternId) : nullptr;
    return c.type == ClipType::Audio || (pat && !pat->notes.empty());
}

static bool says(const QString& name, std::initializer_list<const char*> words) {
    return std::any_of(words.begin(), words.end(), [&](const char* w) { return name.contains(QLatin1String(w), Qt::CaseInsensitive); });
}

static Part partOf(const Project& p, const Track& t) {
    const QString role = arranging::drumRole(t);
    if (pads::is(t)) return Part::Drums;
    if (role == "kick") return Part::Kick;
    if (role == "snare" || role == "clap" || role == "rim") return Part::Snare;
    if (role == "hat" || role == "openhat") return Part::Hat;
    if (role == "shaker" || role == "perc") return Part::Percussion;
    if (role == "bass" || t.type == InstrumentType::Bass808) return Part::Bass;
    if (t.kind == TrackKind::Audio) {
        QString names = t.name;
        bool follows = false;
        for (const Clip& c : p.clips)
            if (c.track == t.id && heard(p, c)) { names += QLatin1Char(' ') + QFileInfo(c.audioPath).completeBaseName(); follows |= c.tempoSync && c.sourceBpm > 0; }
        if (says(names, { "vocal", "voice", "voix", "vox", "singer", "rap", "choir", "adlib", "ad-lib" })) return Part::Voice;
        if (says(names, { "drum", "beat", "break", "top loop" })) return Part::Drums;
        if (says(names, { "bass", "808" })) return Part::Bass;
        return follows ? Part::Chords : Part::Voice;    // a loop, or a recording
    }
    if (says(t.name, { "808", "bass", "sub" })) return Part::Bass;
    // By ear: low notes are a bass, several at once are chords
    int count = 0, together = 0;
    double keys = 0;
    std::map<int, int> starts;
    for (const Clip& c : p.clips) {
        const Pattern* pat = c.track == t.id && heard(p, c) && c.type == ClipType::Notes ? p.pattern(c.patternId) : nullptr;
        if (!pat) continue;
        for (const Note& n : pat->notes) { ++count; keys += n.key + c.transpose; ++starts[n.start / (TICKS_PER_STEP / 2)]; }
    }
    for (const auto& [at, n] : starts) together += n > 2 ? n : 0;
    if (count && keys / count < 46) return Part::Bass;
    if (together * 2 > count || says(t.name, { "pad", "chord", "keys", "piano", "strings" })) return Part::Chords;
    return Part::Lead;
}

std::vector<Row> rows(const Project& p) {
    std::vector<Row> out;
    for (const Track& t : p.tracks)
        if (std::any_of(p.clips.begin(), p.clips.end(), [&](const Clip& c) { return c.track == t.id && heard(p, c); }))
            out.push_back({ t.id, t.name, t.color, partOf(p, t) });
    return out;
}

bool hasMore(const Project& p) {
    const int end = p.loopStart + section::length(p);
    return std::any_of(p.clips.begin(), p.clips.end(), [&](const Clip& c) { return c.start < p.loopStart || c.start + c.length > end; });
}

// ---------------------------------------------------------------------------
// Plan
// ---------------------------------------------------------------------------
std::vector<int> cellsFor(const std::vector<Row>& rows, const Section& s) {
    std::vector<int> cells(rows.size(), Out);
    if (s.parts == QLatin1String("*")) { std::fill(cells.begin(), cells.end(), int(In)); return cells; }
    // When several tracks do the same thing, the chorus has more of them than the rest
    const auto shared = [](Part p) { return p == Part::Percussion || p == Part::Chords || p == Part::Lead; };
    std::map<Part, int> total, seen;
    for (const Row& r : rows) ++total[r.part];
    for (size_t i = 0; i < rows.size(); ++i) {
        const Part part = rows[i].part;
        if (seen[part]++ >= (shared(part) ? (total[part] + 1) / 2 : total[part])) continue;
        const QChar l = letter(part);
        cells[i] = s.parts.contains(l) ? In : s.parts.contains(l.toLower()) ? Late : Out;
    }
    // Never a silence, whatever the song is made of
    if (std::find(cells.begin(), cells.end(), int(In)) == cells.end())
        for (const bool wanted : { true, false })
            for (const Part part : { Part::Chords, Part::Lead, Part::Voice, Part::Percussion, Part::Hat, Part::Bass, Part::Drums, Part::Snare, Part::Kick })
                for (size_t i = 0; i < rows.size(); ++i)
                    if (rows[i].part == part && (!wanted || cells[i] == Late)) { cells[i] = In; return cells; }
    return cells;
}

Plan plan(const std::vector<Row>& rows, const Form& form, bool shorter) {
    Plan out;
    out.rows = rows;
    for (Section s : form.sections) {
        if (shorter && s.bars > 4) s.bars /= 2;
        out.cells.push_back(cellsFor(rows, s));
        out.sections.push_back(std::move(s));
    }
    return out;
}

// ---------------------------------------------------------------------------
// Writing
// ---------------------------------------------------------------------------
// The same clip without its first ticks, or without what is after a length
static void cutStart(Clip& c, int by) {
    if (by <= 0) return;
    if (c.type == ClipType::Automation) { std::vector<AutoPoint> right; automation::split(c.points, right, c.offset + by); c.points = std::move(right); }
    c.start += by;
    c.offset += by;
    c.length -= by;
    c.fadeIn = 0;
}

static void cutEnd(Clip& c, int length) {
    if (length >= c.length) return;
    if (c.type == ClipType::Automation) { std::vector<AutoPoint> right; automation::split(c.points, right, c.offset + length); }
    c.length = length;
    c.fadeOut = 0;
}

namespace {

// The clips of a track in the loop section, that starts at 0
struct Loop {
    std::vector<Clip> clips;
    int length = TICKS_PER_BAR;
    int period = 0;             // one clip of notes that can go on by itself: how long until it repeats

    // Repeats between two ticks of the song; `anchor` is where the loop starts from its beginning
    void lay(Project& p, int anchor, int begin, int end) const {
        if (end <= begin) return;
        if (period) {
            Clip c = clips.front();
            c.id = p.newId();
            c.start = begin;
            c.length = end - begin;
            c.offset = (c.offset + begin - anchor) % period;
            p.clips.push_back(std::move(c));
            return;
        }
        for (int at = anchor; at < end; at += length)
            for (Clip c : clips) {
                c.start += at;
                if (c.start >= end || c.start + c.length <= begin) continue;
                cutStart(c, begin - c.start);
                cutEnd(c, end - c.start);
                c.id = p.newId();
                p.clips.push_back(std::move(c));
            }
    }
};

Loop loopOf(const Project& p, int track) {
    Loop loop;
    loop.length = section::length(p);
    int notes = 0;
    for (Clip c : p.clips) {
        if (c.track != track || c.muted || !inLoop(p, c)) continue;
        c.start -= p.loopStart;
        cutStart(c, -c.start);
        cutEnd(c, loop.length - c.start);
        notes += c.type == ClipType::Notes;
        loop.clips.push_back(std::move(c));
    }
    const Pattern* pat = loop.clips.size() == 1 && notes == 1 ? p.pattern(loop.clips[0].patternId) : nullptr;
    const int period = pat ? std::max(TICKS_PER_STEP, pat->length) : 0;
    if (pat && loop.clips[0].start == 0 && loop.clips[0].length == loop.length && loop.length % period == 0) loop.period = period;
    return loop;
}

} // namespace

static bool stopsForBreath(Part part, Breath b) {
    if (b == Breath::Beat) return part <= Part::Drums;
    return b == Breath::Bar && part <= Part::Bass;
}

// The last bar before a chorus: the drum that is there for that plays faster and faster. first: the clips from
// this one on are its own; they get notes of their own, those of the rest of the song do not change
static void fillBar(Project& p, const Track& t, size_t first, int from, int bar) {
    Pattern fill;
    fill.id = p.newId();
    fill.length = bar;
    for (size_t i = first; i < p.clips.size(); ++i) {
        const Clip& c = p.clips[i];
        const Pattern* pat = c.type == ClipType::Notes ? p.pattern(c.patternId) : nullptr;
        if (!pat) continue;
        const int period = std::max(TICKS_PER_STEP, pat->length);
        fill.swing = pat->swing;
        for (Note n : pat->notes) {
            if (n.start >= period) continue;
            for (int at = c.start + ((n.start - c.offset) % period + period) % period; at < c.start + c.length; at += period) {
                n.start = at - from;
                n.key = std::clamp(n.key + c.transpose, 0, 127);
                fill.notes.push_back(n);
            }
        }
    }
    int key = fill.notes.empty() ? 60 : fill.notes.front().key;
    std::vector<Note> others;
    if (pads::is(t)) {          // on drum pads, the snare fills and the others go on
        int pad = -1;
        for (const char* role : { "snare", "clap", "rim", "perc" }) if (pad < 0) pad = pads::padFor(t, QLatin1String(role));
        if (pad < 0) return;
        key = pads::keyOf(pad);
        std::copy_if(fill.notes.begin(), fill.notes.end(), std::back_inserter(others), [key](const Note& n) { return n.key != key; });
        std::erase_if(fill.notes, [key](const Note& n) { return n.key != key; });
    }
    steps::ending(fill, steps::Ending::BuildUp, key, bar, 1);
    fill.notes.insert(fill.notes.end(), others.begin(), others.end());
    Clip c;
    c.id = p.newId();
    c.track = t.id;
    c.start = from;
    c.length = bar;
    c.patternId = fill.id;
    p.clips.erase(p.clips.begin() + std::ptrdiff_t(first), p.clips.end());
    p.clips.push_back(std::move(c));
    p.patterns.push_back(std::move(fill));
}

int write(Project& p, const Plan& plan, const Options& o) {
    const int bar = p.meter.barTicks(), loop = section::length(p);
    const int origin = o.after ? p.songLengthTicks() : 0;
    std::vector<std::pair<const Row*, Loop>> loops;
    for (const Row& r : plan.rows) loops.push_back({ &r, loopOf(p, r.track) });
    // Automation of what is not in the plan (the master, a bus) goes on all along
    std::vector<Loop> always;
    const auto planned = [&](int track) { return std::any_of(plan.rows.begin(), plan.rows.end(), [&](const Row& r) { return r.track == track; }); };
    std::vector<int> others { MASTER_ID };
    for (const Track& t : p.tracks) others.push_back(t.id);
    for (const int id : others)
        if (!planned(id))
            if (Loop l = loopOf(p, id); std::any_of(l.clips.begin(), l.clips.end(), [](const Clip& c) { return c.type == ClipType::Automation; })) always.push_back(std::move(l));

    if (!o.after) {
        p.bpm = p.tempoAt(p.loopStart);
        p.tempos.clear();
        p.clips.clear();
        p.markers.clear();
        for (LyricLine& l : p.lyrics) l.tick = -1;      // the words are kept, and wait for their new place
    }

    int at = origin, best = -1;
    for (size_t s = 0; s < plan.sections.size(); ++s) {
        const Section& now = plan.sections[s];
        const int length = now.bars * bar, end = at + length;
        const bool breath = o.breath != Breath::None && s + 1 < plan.sections.size() && plan.sections[s + 1].breath;
        // A breath is never most of what is there
        const int rest = o.breath == Breath::Bar && now.bars >= 2 ? bar : p.meter.pulseTicks();
        const int half = now.bars > 1 ? (now.bars + 1) / 2 * bar : 0;
        // The drum that fills the last bar: a snare rather than something else
        int filler = -1;
        if (breath && o.breath == Breath::Fill && now.bars >= 2)
            for (const Part part : { Part::Snare, Part::Drums, Part::Percussion })
                for (size_t r = 0; r < loops.size() && filler < 0; ++r) {
                    const Track* t = p.track(loops[r].first->track);
                    if (loops[r].first->part == part && plan.cells[s][r] != Out && t && t->isInstrument()) filler = int(r);
                }
        int playing = 0;
        for (size_t r = 0; r < loops.size(); ++r) {
            const int cell = plan.cells[s][r];
            if (cell == Out) continue;
            playing += cell == In;
            const int begin = cell == Late ? at + half : at;
            const int stop = breath && stopsForBreath(loops[r].first->part, o.breath) ? end - rest : end;
            if (int(r) != filler) { if (stop > begin) loops[r].second.lay(p, at, begin, stop); continue; }
            loops[r].second.lay(p, at, begin, end - bar);
            const size_t first = p.clips.size();
            loops[r].second.lay(p, at, end - bar, end);
            if (const Track* t = p.track(loops[r].first->track)) fillBar(p, *t, first, end - bar, bar);
        }
        for (const Loop& l : always) l.lay(p, at, at, end);
        p.markers.push_back({ at, now.name });
        if (playing > best) { best = playing; p.loopStart = at; p.loopEnd = at + std::min(loop, length); }
        at = end;
    }
    p.sortMarkers();
    p.looping = false;
    p.removeUnusedPatterns();
    ++p.structureVersion;
    return origin;
}

} // namespace halfstar::songform
