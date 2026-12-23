#include "Sampling.h"
#include "Warp.h"

#include <QFileInfo>
#include <algorithm>
#include <cmath>
#include <set>

namespace halfstar::sampling {

void setSound(Track& t, const QString& path) {
    t.samplePath = path;
    t.slicePoints.clear();
    if (t.type != InstrumentType::Sampler || t.params.size() < size_t(SamplerP::Count)) return;
    t.params[SamplerP::Slices] = 0;
    t.params[SamplerP::Start] = 0;
    t.params[SamplerP::End] = 1;
    t.params[SamplerP::LoopStart] = 0;
}

std::vector<Note> sliceNotes(const std::vector<float>& slices, double seconds, double bpm, int root) {
    std::vector<Note> out;
    const double ticks = bpm > 0 ? seconds * bpm / 60.0 * PPQ : double(slices.size()) * TICKS_PER_STEP;
    auto at = [&](size_t i) {
        if (i >= slices.size()) return int(std::lround(ticks));
        return bpm > 0 ? int(std::lround(double(slices[i]) * ticks)) : int(i) * TICKS_PER_STEP;
    };
    for (size_t i = 0; i < slices.size() && root + int(i) < 128; ++i) {
        Note n;
        n.start = at(i);
        n.length = std::max(1, at(i + 1) - n.start);
        n.key = root + int(i);
        n.velocity = 0.85f;
        out.push_back(n);
    }
    return out;
}

int sourceTicks(const Clip& c, double seconds, double projectBpm) {
    if (c.tempoSync && !c.warp.empty()) return int(std::lround(warp::tickAt(c, seconds)));
    return int(std::lround(seconds * (c.tempoSync && c.sourceBpm > 1 ? c.sourceBpm : projectBpm) / 60.0 * PPQ));
}

void setClipTempo(Clip& c, double bpm) {
    if (bpm < 20 || bpm > 400) return;
    if (c.tempoSync && c.sourceBpm > 1) {
        const double k = bpm / c.sourceBpm;
        auto scaled = [k](int v) { return int(std::lround(v * k)); };
        c.length = std::max(1, scaled(c.length));
        c.offset = scaled(c.offset);
        c.takeLength = scaled(c.takeLength);
        for (SungTake& t : c.sung) {
            t.shift = scaled(t.shift);
            t.sourceBpm *= k;
            for (WarpPoint& p : t.warp) p.tick = scaled(p.tick);
        }
        c.fadeIn = scaled(c.fadeIn);
        c.fadeOut = scaled(c.fadeOut);
        for (WarpPoint& p : c.warp) p.tick = scaled(p.tick);
        for (AutoPoint& p : c.points) p.tick = scaled(p.tick);
    }
    c.sourceBpm = bpm;
}

void reverseClip(Clip& c, const QString& path, double seconds, double projectBpm) {
    const int all = sourceTicks(c, seconds, projectBpm);
    c.offset = std::max(0, all - c.offset - c.length);
    // The volume line too: what was the way to a point is now the way from it
    std::vector<AutoPoint> line(c.points.rbegin(), c.points.rend());
    for (size_t i = 0; i < line.size(); ++i) {
        line[i].tick = all - line[i].tick;
        const AutoPoint before = i + 1 < line.size() ? line[i + 1] : AutoPoint {};
        line[i].curve = -before.curve;
        line[i].hold = false;
    }
    c.points = std::move(line);
    c.audioPath = path;
    c.warp.clear();
    c.voice.clear();
    c.takes = 1;            // backwards, only the take that was chosen is left
    c.take = c.takeLength = 0;
    c.sung.clear();
    std::swap(c.fadeIn, c.fadeOut);
}

int clipToSampler(Project& p, int clipId, const std::vector<float>& slices, double seconds) {
    const Clip* source = p.clip(clipId);
    if (!source || source->type != ClipType::Audio || slices.size() < 2) return 0;
    const Clip c = *source;     // adding a track or a clip moves the others in memory
    // The slices are played where the clip puts them
    const bool warped = c.tempoSync && !c.warp.empty();
    // Only what the clip plays: its start and its end are slices too
    const double all = std::max(1, sourceTicks(c, seconds, p.tempoAt(c.start)));
    const auto part = [&](double tick) { return float(std::clamp(warped ? warp::secondsAt(c, tick) / std::max(0.01, seconds) : tick / all, 0.0, 1.0)); };
    const float head = part(c.offset), tail = part(c.offset + c.length);
    const float close = float(0.01 / std::max(0.01, seconds));   // 10 ms
    std::vector<float> cut { head };
    for (const float f : slices) if (f > head + close && f < tail - close) cut.push_back(f);
    if (tail < 1.f - close) cut.push_back(tail);
    if (cut.size() < 2) return 0;
    const Track* from = p.track(c.track);
    const float volume = from ? from->volume : 0.8f, pan = from ? from->pan : 0.f;

    Track& t = p.addTrack(TrackKind::Instrument, InstrumentType::Sampler, (c.name.isEmpty() ? QFileInfo(c.audioPath).completeBaseName().left(18) : c.name) + QStringLiteral(" slices"));
    const int id = t.id;
    setSound(t, c.audioPath);
    t.volume = volume;
    t.pan = pan;
    t.params[SamplerP::Slices] = BY_HAND;
    t.params[SamplerP::Pitch] = std::clamp(std::round(c.pitch), -24.f, 24.f);
    t.slicePoints = cut;

    const int root = int(t.params[SamplerP::RootKey]);
    const double bpm = c.tempoSync && c.sourceBpm > 1 ? c.sourceBpm : p.tempoAt(c.start);
    std::vector<Note> notes = sliceNotes(cut, seconds, bpm, root);
    if (warped)
        for (size_t i = 0; i < notes.size(); ++i) {
            notes[i].start = int(std::lround(warp::tickAt(c, double(cut[i]) * seconds)));
            notes[i].length = std::max(1, int(std::lround(warp::tickAt(c, (i + 1 < cut.size() ? double(cut[i + 1]) : 1.0) * seconds))) - notes[i].start);
        }
    for (Note& n : notes) n.start -= c.offset;
    std::erase_if(notes, [&](const Note& n) { return n.start < 0 || n.start >= c.length - 1; });
    for (Note& n : notes) n.length = std::min(n.length, c.length - n.start);
    Clip& played = p.addNoteClip(id, c.start, c.length, c.length);
    if (Pattern* pat = p.pattern(played.patternId)) pat->notes = std::move(notes);
    if (Clip* original = p.clip(clipId)) original->muted = true;
    ++p.structureVersion;
    return id;
}

void tuneTo(Project& p, int trackId, double note) {
    Track* t = p.track(trackId);
    if (!t || t->type != InstrumentType::Sampler || note < 0 || t->params.size() < size_t(SamplerP::Count)) return;
    const int nearest = int(std::lround(note)), before = int(t->params[SamplerP::RootKey]);
    int by = ((nearest - before) % 12 + 12) % 12;
    if (by > 6) by -= 12;
    if (before + by < 24) by += 12;
    if (before + by > 96) by -= 12;
    t->params[SamplerP::RootKey] = float(before + by);
    t->params[SamplerP::Fine] = float(-(note - nearest) * 100);
    if (!by) return;
    std::set<int> patterns;
    for (const Clip& c : p.clips) if (c.track == trackId && c.type == ClipType::Notes) patterns.insert(c.patternId);
    for (const int id : patterns) if (Pattern* pat = p.pattern(id)) for (Note& n : pat->notes) n.key = std::clamp(n.key + by, 0, 127);
}

} // namespace halfstar::sampling
