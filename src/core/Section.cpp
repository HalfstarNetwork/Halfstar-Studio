#include "Section.h"

#include <algorithm>
#include <numeric>

namespace halfstar::section {

std::vector<SectionClip> clips(const Project& p, int track) {
    const int start = p.loopStart, end = start + length(p);
    std::vector<SectionClip> out;
    for (const Clip& c : p.clips) {
        if (c.type != ClipType::Notes || c.track != track || c.start >= end || c.start + c.length <= start) continue;
        const Pattern* pat = p.pattern(c.patternId);
        if (!pat) continue;
        SectionClip s;
        s.clip = c.id;
        s.patternId = c.patternId;
        s.period = std::max(TICKS_PER_STEP, pat->length);
        const int first = std::max(c.start, start);
        s.from = first - start;
        s.to = std::min(c.start + c.length, end) - start;
        s.local = SectionClip::mod(first - c.start + c.offset, s.period);
        out.push_back(s);
    }
    std::sort(out.begin(), out.end(), [](const SectionClip& a, const SectionClip& b) { return a.from < b.from; });
    return out;
}

bool active(const Project& p, int track, int preferred, SectionClip* out) {
    const auto all = clips(p, track);
    if (all.empty()) return false;
    const auto it = std::find_if(all.begin(), all.end(), [&](const SectionClip& s) { return s.clip == preferred; });
    *out = it != all.end() ? *it : all.front();
    return true;
}

int clipAt(Project& p, int track, int tick, bool create, bool* created) {
    if (created) *created = false;
    const Track* t = p.track(track);
    if (!t || !t->isInstrument()) return 0;
    if (const Clip* c = p.noteClipAt(track, tick)) return c->id;
    if (!create) return 0;
    int from = p.loopStart, to = p.loopStart + length(p);
    for (const Clip& c : p.clips) {
        if (c.type != ClipType::Notes || c.track != track) continue;
        if (c.start + c.length <= tick) from = std::max(from, c.start + c.length);
        if (c.start > tick) to = std::min(to, c.start);
    }
    if (tick < from || tick >= to) return 0;
    if (created) *created = true;
    // a long loop starts as a phrase that repeats
    const int span = to - from;
    return p.addNoteClip(track, from, span, span <= 8 * TICKS_PER_BAR ? span : 4 * TICKS_PER_BAR).id;
}

void unroll(Pattern& pattern, int ticks) {
    const int period = std::max(TICKS_PER_STEP, pattern.length);
    if (period >= ticks) return;
    std::erase_if(pattern.notes, [&](const Note& n) { return n.start >= period; }); // never heard
    const std::vector<Note> once = pattern.notes;
    int length = period;
    for (; length < ticks; length += period)
        for (Note n : once) { n.start += length; pattern.notes.push_back(n); }
    pattern.length = length;
}

void focus(Project& p, const Clip& clip, int tick) {
    const Pattern* pat = p.pattern(clip.patternId);
    const int span = pat ? std::min(clip.length, std::max(pat->length, TICKS_PER_BAR)) : clip.length;
    const int start = clip.start + (tick > clip.start && tick < clip.start + clip.length ? (tick - clip.start) / span * span : 0);
    p.loopStart = start / TICKS_PER_BAR * TICKS_PER_BAR;
    p.loopEnd = std::max(p.loopStart + TICKS_PER_BAR, (start + span + TICKS_PER_BAR - 1) / TICKS_PER_BAR * TICKS_PER_BAR);
}

int barsToMeet(const Project& p) {
    long long all = TICKS_PER_BAR;
    for (const Track& t : p.tracks)
        for (const SectionClip& s : clips(p, t.id)) {
            all = std::lcm(all, (long long)(s.period));
            if (all > 32 * TICKS_PER_BAR) return 0;
        }
    return int(all / TICKS_PER_BAR);
}

void extend(Project& p, int bars) {
    const int was = p.loopStart + length(p), now = p.loopStart + std::max(1, bars) * TICKS_PER_BAR;
    if (now > was)
        for (Clip& c : p.clips) {
            if (c.type != ClipType::Notes || c.start >= was || c.start + c.length != was) continue;
            int end = now;
            for (const Clip& o : p.clips) if (o.type == ClipType::Notes && o.track == c.track && o.start >= was) end = std::min(end, o.start);
            c.length = std::max(c.length, end - c.start);
        }
    p.loopEnd = now;
}

QString text(const Project& p) {
    const int first = p.loopStart / TICKS_PER_BAR + 1, bars = length(p) / TICKS_PER_BAR;
    return bars == 1 ? QStringLiteral("Bar %1").arg(first) : QStringLiteral("Bars %1 – %2").arg(first).arg(first + bars - 1);
}

} // namespace halfstar::section
