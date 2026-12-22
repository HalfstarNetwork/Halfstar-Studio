#include "AudioCuts.h"
#include "App.h"
#include "Sampling.h"
#include "Warp.h"
#include "audio/Sample.h"

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <algorithm>
#include <cmath>

namespace halfstar::cuts {

static double secondsAt(const Clip& c, double tick, double projectBpm) {
    if (c.tempoSync && !c.warp.empty()) return warp::secondsAt(c, tick);
    return tick / PPQ * 60.0 / (c.tempoSync && c.sourceBpm > 1 ? c.sourceBpm : projectBpm);
}

std::vector<Part> phrases(const Clip& c, const Sample& s, double bpm) {
    // Loudness every 5 ms, in dB, over the part that is played
    const double rate = s.sampleRate;
    const int hop = std::max(32, int(rate * 0.005));
    const int first = std::clamp(int(secondsAt(c, c.offset, bpm) * rate), 0, s.frames());
    const int last = std::clamp(int(secondsAt(c, c.offset + c.length, bpm) * rate), first, s.frames());
    std::vector<float> db;
    for (int at = first; at + hop <= last; at += hop) {
        double sum = 0;
        for (int k = at; k < at + hop; ++k) sum += double(s.left[size_t(k)]) * s.left[size_t(k)] + double(s.right[size_t(k)]) * s.right[size_t(k)];
        db.push_back(float(10 * std::log10(sum / (2.0 * hop) + 1e-10)));
    }
    if (db.empty()) return {};
    std::vector<float> sorted = db;
    std::sort(sorted.begin(), sorted.end());
    const auto part = [&](double q) { return sorted[size_t(q * double(sorted.size() - 1))]; };
    const float loud = part(0.97), noise = part(0.05);
    if (loud < -70) return {};
    // Above the noise of the room, and never more than 50 dB under what is loud. No room heard: all of it is music
    if (loud - noise < 12) return { { c.offset, c.offset + c.length } };
    const float opens = std::clamp(noise + (loud - noise) * 0.35f, loud - 50, loud - 18), closes = opens - 6;

    constexpr double GAP = 0.3, BEFORE = 0.04, AFTER = 0.15, SHORTEST = 0.03;
    std::vector<std::pair<double, double>> heard;       // seconds in the file
    const double step = hop / rate, begin = first / rate;
    for (size_t i = 0; i < db.size(); ++i) {
        if (db[i] < opens) continue;
        size_t from = i;
        while (from > 0 && db[from - 1] >= closes) --from;      // the breath before the word
        while (i + 1 < db.size() && db[i + 1] >= closes) ++i;
        const double a = begin + double(from) * step, b = begin + double(i + 1) * step;
        if (!heard.empty() && a - heard.back().second < GAP + BEFORE + AFTER) heard.back().second = b;
        else heard.push_back({ a, b });
    }
    std::erase_if(heard, [&](const auto& h) { return h.second - h.first < SHORTEST; });     // a click
    std::vector<Part> out;
    for (const auto& [a, b] : heard) {
        const int from = std::max(c.offset, int(std::floor(sampling::sourceTicks(c, std::max(0.0, a - BEFORE), bpm))));
        const int to = std::min(c.offset + c.length, sampling::sourceTicks(c, b + AFTER, bpm) + 1);
        if (to > from) out.push_back({ from, to });
    }
    return out;
}

clips::Ids keep(Project& p, int id, const std::vector<Part>& parts) {
    const Clip* found = p.clip(id);
    if (!found || parts.empty()) return { id };
    const Clip whole = *found;
    clips::Ids out;
    for (size_t i = 0; i < parts.size(); ++i) {
        Clip c = whole;
        c.offset = parts[i].first;
        c.start = whole.start + parts[i].first - whole.offset;
        c.length = parts[i].second - parts[i].first;
        if (parts[i].first > whole.offset) c.fadeIn = 0;
        if (parts[i].second < whole.offset + whole.length) c.fadeOut = 0;
        c.fadeIn = std::min(c.fadeIn, c.length);
        c.fadeOut = std::min(c.fadeOut, c.length - c.fadeIn);
        if (i == 0) { *p.clip(id) = c; out.insert(id); continue; }
        c.id = p.newId();
        out.insert(c.id);
        p.clips.push_back(std::move(c));
    }
    ++p.structureVersion;
    return out;
}

const ParamInfo& lineInfo() {
    static const ParamInfo info { QStringLiteral("Volume"), -36.f, 12.f, 0.f, ParamKind::Linear, QStringLiteral("dB") };
    return info;
}

float lineGain(float value) {
    if (value <= 0.f) return 0.f;
    return std::pow(10.f, (value - LINE_FLAT) * 48.f / 20.f) * std::min(1.f, value * 20.f);     // to silence at the very bottom
}

void startLine(Clip& c) { c.points = { { c.offset, LINE_FLAT }, { c.offset + c.length, LINE_FLAT } }; }

bool seamless(const Clip& a, const Clip& b) {
    return a.type == ClipType::Audio && b.type == ClipType::Audio && a.track == b.track && a.start + a.length == b.start && a.offset + a.length == b.offset
        && a.gain == b.gain && a.pitch == b.pitch && a.tempoSync == b.tempoSync && a.sourceBpm == b.sourceBpm && a.fadeOut == 0 && b.fadeIn == 0
        && a.warp.size() == b.warp.size() && a.voice.size() == b.voice.size() && a.points.size() == b.points.size() && a.audioPath == b.audioPath;
}

int crossfade(Project& p, const clips::Ids& ids, const std::map<int, int>& soundLengths) {
    constexpr int SHORT = 6;        // a cut: 30 ms at 120 BPM
    std::vector<Clip*> picked;
    for (Clip& c : p.clips) if (ids.count(c.id) && c.type == ClipType::Audio) picked.push_back(&c);
    std::stable_sort(picked.begin(), picked.end(), [](const Clip* a, const Clip* b) { return a->track != b->track ? a->track < b->track : a->start < b->start; });
    int joints = 0;
    for (size_t i = 0; i + 1 < picked.size(); ++i) {
        Clip& a = *picked[i];
        Clip& b = *picked[i + 1];
        const int endA = a.start + a.length, endB = b.start + b.length;
        if (a.track != b.track || b.start > endA + 1 || endB <= endA || seamless(a, b)) continue;
        if (endA - b.start < SHORT) {
            // Each gives half of it, or the other one gives more
            const int wanted = SHORT - (endA - b.start);
            const auto length = soundLengths.find(a.id);
            const int right = length == soundLengths.end() ? 0 : std::max(0, length->second - a.offset - a.length), left = std::max(0, std::min(b.offset, b.start));
            int give = std::min(left, wanted / 2);
            const int take = std::min(right, wanted - give);
            give = std::min(left, wanted - take);
            a.length += take;
            b.start -= give;
            b.offset -= give;
            b.length += give;
        }
        const int over = std::min({ a.start + a.length - b.start, a.length, b.length });
        if (over <= 0) continue;
        a.fadeOut = over;
        b.fadeIn = over;
        a.fadeIn = std::min(a.fadeIn, a.length - over);
        b.fadeOut = std::min(b.fadeOut, b.length - over);
        ++joints;
    }
    if (joints) ++p.structureVersion;
    return joints;
}

int joinNotes(Project& p, const clips::Ids& ids, int track) {
    std::vector<Clip> from;
    for (const Clip& c : p.clips) if (ids.count(c.id) && c.track == track && c.type == ClipType::Notes && !c.muted) from.push_back(c);
    if (from.size() < 2) return 0;
    std::stable_sort(from.begin(), from.end(), [](const Clip& a, const Clip& b) { return a.start < b.start; });
    const int start = from.front().start;
    int end = start;
    std::vector<Note> notes;
    clips::Ids gone;
    for (const Clip& c : from) {
        gone.insert(c.id);
        end = std::max(end, c.start + c.length);
        const Pattern* pat = p.pattern(c.patternId);
        if (!pat) continue;
        const int period = std::max(TICKS_PER_STEP, pat->length), stop = c.start + c.length;
        const int swing = int(std::lround(pat->swing * TICKS_PER_STEP * 0.66));
        for (int rep = c.start - c.offset; rep < stop; rep += period)
            for (Note n : pat->notes) {
                if (n.start >= period) continue;
                const int at = rep + n.start + (n.start % (2 * TICKS_PER_STEP) == TICKS_PER_STEP ? swing : 0);
                if (at < c.start || at >= stop) continue;
                n.length = std::max(1, std::min(n.length, stop - at));
                n.start = at - start;
                n.key = std::clamp(n.key + c.transpose, 0, 127);
                notes.push_back(n);
            }
    }
    std::stable_sort(notes.begin(), notes.end(), [](const Note& a, const Note& b) { return a.start < b.start; });
    Clip& made = p.addNoteClip(track, start, end - start);
    made.name = from.front().name;
    made.color = from.front().color;
    const int id = made.id;
    p.pattern(made.patternId)->notes = std::move(notes);
    clips::remove(p, gone);
    ++p.structureVersion;
    return id;
}

int joinAudio(const clips::Ids& ids, int track, QString* error) {
    auto& a = App::get();
    std::vector<int> from;
    int start = 0, end = 0;
    QString name;
    TempoMap tempo;
    {
        auto g = a.project().lock();
        const Clip* first = nullptr;
        for (const Clip& c : a.project().clips) {
            if (!ids.count(c.id) || c.track != track || c.type != ClipType::Audio || c.muted) continue;
            from.push_back(c.id);
            if (!first || c.start < first->start) first = &c;
            end = std::max(end, c.start + c.length);
        }
        if (from.size() < 2) return 0;
        start = first->start;
        name = first->name.isEmpty() ? a.project().track(track)->name : first->name;
        tempo = a.project().tempoMap();
    }
    std::vector<float> L, R;
    a.engine().renderClips(from, start, end, L, R);
    QString file = name;
    file.replace(QRegularExpression(QStringLiteral("[^\\w\\- ]")), QStringLiteral("_"));
    const QDir dir(a.engine().recordingsDir());
    QString path;
    for (int i = 1; path.isEmpty() || QFileInfo::exists(path); ++i) path = dir.filePath(QStringLiteral("Joined %1 %2.wav").arg(file).arg(i));
    if (!SampleCache::writeWav(path, L.data(), R.data(), int(L.size()), int(a.engine().sampleRate()), 32, error)) return 0;

    auto g = a.project().lock();
    Project& p = a.project();
    Clip made;
    made.id = p.newId();
    made.type = ClipType::Audio;
    made.track = track;
    made.start = start;
    made.length = end - start;
    made.audioPath = path;
    made.name = name;
    if (const Clip* c = p.clip(from.front())) made.color = c->color;
    made.tempoSync = tempo.steady(start, end);
    made.sourceBpm = tempo.bpmAt(start);
    clips::remove(p, clips::Ids(from.begin(), from.end()));
    p.clips.push_back(made);
    ++p.structureVersion;
    return made.id;
}

} // namespace halfstar::cuts
