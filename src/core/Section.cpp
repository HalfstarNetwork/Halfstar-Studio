#include "Section.h"
#include "Turns.h"

#include <algorithm>
#include <numeric>
#include <set>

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
    return p.addNoteClip(track, from, span, span <= 8 * p.meter.barTicks() ? span : 4 * p.meter.barTicks()).id;
}

void unroll(Pattern& pattern, int ticks) {
    const int period = std::max(TICKS_PER_STEP, pattern.length);
    if (period >= ticks) return;
    std::erase_if(pattern.notes, [&](const Note& n) { return n.start >= period; }); // never heard
    const std::vector<Note> once = std::move(pattern.notes);
    pattern.notes.clear();
    const int times = (ticks + period - 1) / period;
    for (int time = 0; time < times; ++time)
        for (Note n : once) {
            // One that waits for its turn is written where it plays. "The first time" goes on for the whole
            const bool first = n.every == 0 && time == 0;
            if (!first && !turns::plays(n, time)) continue;
            if (!first) turns::set(n, { 1, 1 });
            n.start += time * period;
            pattern.notes.push_back(n);
        }
    pattern.length = times * period;
}

void focus(Project& p, const Clip& clip, int tick) {
    const Pattern* pat = p.pattern(clip.patternId);
    const int span = pat ? std::min(clip.length, std::max(pat->length, p.meter.barTicks())) : clip.length;
    const int start = clip.start + (tick > clip.start && tick < clip.start + clip.length ? (tick - clip.start) / span * span : 0);
    p.loopStart = start / p.meter.barTicks() * p.meter.barTicks();
    p.loopEnd = std::max(p.loopStart + p.meter.barTicks(), p.meter.roundUp(start + span));
}

int barsToMeet(const Project& p) {
    long long all = p.meter.barTicks();
    for (const Track& t : p.tracks)
        for (const SectionClip& s : clips(p, t.id)) {
            all = std::lcm(all, (long long)(s.period));
            if (all > 32 * p.meter.barTicks()) return 0;
        }
    return int(all / p.meter.barTicks());
}

void extend(Project& p, int bars) {
    const int was = p.loopStart + length(p), now = p.loopStart + std::max(1, bars) * p.meter.barTicks();
    if (now > was)
        for (Clip& c : p.clips) {
            if (c.type != ClipType::Notes || c.start >= was || c.start + c.length != was) continue;
            int end = now;
            for (const Clip& o : p.clips) if (o.type == ClipType::Notes && o.track == c.track && o.start >= was) end = std::min(end, o.start);
            c.length = std::max(c.length, end - c.start);
        }
    p.loopEnd = now;
}

void setMeter(Project& p, TimeSignature meter) {
    if (!meter.valid() || meter == p.meter) return;
    const int was = p.meter.barTicks(), now = meter.barTicks();
    const int first = p.loopStart / was, bars = std::max(1, length(p) / was);
    // What is empty follows; the music that is there keeps its length
    std::set<int> resized;
    for (Clip& c : p.clips) {
        Pattern* pat = c.type == ClipType::Notes ? p.pattern(c.patternId) : nullptr;
        if (!pat || c.start % was || c.length % was || c.offset) continue;
        const bool fits = resized.count(pat->id) || (pat->notes.empty() && pat->length % was == 0);
        const bool alone = std::none_of(p.clips.begin(), p.clips.end(), [&](const Clip& o) {
            const Pattern* other = o.type == ClipType::Notes && o.track == c.track ? p.pattern(o.patternId) : nullptr;
            return other && !other->notes.empty();
        });
        if (!fits || !alone) continue;
        if (resized.insert(pat->id).second) pat->length = pat->length / was * now;
        c.start = c.start / was * now;
        c.length = c.length / was * now;
    }
    p.meter = meter;
    p.loopStart = first * now;
    p.loopEnd = p.loopStart + bars * now;
}

QString text(const Project& p) {
    const int first = p.loopStart / p.meter.barTicks() + 1, bars = length(p) / p.meter.barTicks();
    return bars == 1 ? QStringLiteral("Bar %1").arg(first) : QStringLiteral("Bars %1 – %2").arg(first).arg(first + bars - 1);
}

} // namespace halfstar::section
