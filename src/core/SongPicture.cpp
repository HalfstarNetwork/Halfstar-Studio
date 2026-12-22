#include "SongPicture.h"

#include <algorithm>

namespace halfstar {

SongPicture SongPicture::of(const Project& p) {
    constexpr int kRows = 16;
    constexpr size_t kMarks = 1500;         // more would not be seen on a small picture
    SongPicture out;
    out.length = p.songLengthTicks();
    for (const Track& t : p.tracks) {
        if (out.rows >= kRows) break;
        int low = 127, high = 0;
        bool plays = false;
        for (const Clip& c : p.clips) {
            if (c.track != t.id || c.type == ClipType::Automation) continue;
            if (c.type == ClipType::Audio) { plays = true; continue; }
            if (const Pattern* pat = p.pattern(c.patternId))
                for (const Note& n : pat->notes) { low = std::min(low, n.key); high = std::max(high, n.key); plays = true; }
        }
        if (!plays) continue;
        const int row = out.rows++;
        for (const Clip& c : p.clips) {
            if (c.track != t.id || c.type == ClipType::Automation || c.muted) continue;
            const QColor color = c.color.isValid() ? c.color : t.color;
            const int end = c.start + c.length;
            out.marks.push_back({ row, c.start, end, -1.f, c.type == ClipType::Audio, color });
            const Pattern* pat = c.type == ClipType::Notes ? p.pattern(c.patternId) : nullptr;
            if (!pat || pat->notes.empty()) continue;
            const int period = std::max(TICKS_PER_STEP, pat->length), first = c.start - c.offset;
            for (int at = first + std::max(0, (c.start - first) / period) * period; at < end && out.marks.size() < kMarks; at += period)
                for (const Note& n : pat->notes) {
                    const int from = at + n.start;
                    if (n.mute || n.start >= period || from < c.start || from >= end || out.marks.size() >= kMarks) continue;
                    out.marks.push_back({ row, from, std::min(end, from + n.length), high > low ? float(n.key - low) / float(high - low) : 0.5f, false, color });
                }
        }
    }
    if (!out.rows) out.length = 0;
    return out;
}

} // namespace halfstar
