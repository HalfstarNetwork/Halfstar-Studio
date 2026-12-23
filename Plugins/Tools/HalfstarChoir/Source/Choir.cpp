#include "Choir.h"
#include "core/Arranging.h"
#include "core/Groups.h"
#include "core/NoteEdits.h"
#include "core/Warp.h"

#include <algorithm>
#include <cmath>

namespace halfstar::choir {

const std::vector<Part>& parts() {
    static const std::vector<Part> all {
        { "Third higher", "The second voice of most choruses", 2, false },
        { "Third lower", "Close and warm, under the melody", -2, false },
        { "Sixth lower", "Further below: fuller, and the melody stays in front", -5, false },
        { "Octave higher", "Thin and bright, for a hook", 7, false },
        { "Octave lower", "Deep, for a verse or a rap", -7, false },
        { "Same notes", "Twice, left and right: a wider voice", 0, true },
    };
    return all;
}

static int mod12(int n) { return ((n % 12) + 12) % 12; }

songwriter::Key keyOf(const Project& p, const std::vector<voice::Sung>& sung) {
    if (p.scale != ScaleType::None) return { p.scaleRoot, p.scale, true };
    double weight[12] = {};
    for (const auto& n : sung) weight[mod12(int(std::lround(n.pitch)))] += n.to - n.from;
    // How much each note matters in a major and in a minor key (Krumhansl and Kessler)
    static constexpr double PROFILE[2][12] = { { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 },
                                               { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 } };
    int root = 0, minor = 0;
    double best = -1e18;
    for (int m = 0; m < 2; ++m)
        for (int r = 0; r < 12; ++r) {
            double mean = 0, score = 0;
            for (const double w : PROFILE[m]) mean += w / 12;
            double size = 0;
            for (int k = 0; k < 12; ++k) { const double w = PROFILE[m][k] - mean; score += weight[(r + k) % 12] * w; size += w * w; }
            score /= std::sqrt(size);
            if (score > best) { best = score; root = r; minor = m; }
        }
    return { root, minor ? ScaleType::Minor : ScaleType::Major, true };
}

int along(int key, int degrees, const songwriter::Key& scale, const std::vector<int>& chord) {
    if (degrees % 7 == 0) return key + degrees / 7 * 12;
    const int wanted = scale.note(scale.degreeOf(key, 0) + degrees, 0);
    std::set<int> played;
    for (const int k : chord) played.insert(mod12(k));
    if (played.size() < 3 || played.count(mod12(wanted))) return wanted;
    // A note of the chord nearby sounds better, unless it is too close to the melody
    for (const int by : { 1, -1, 2, -2 })
        if (played.count(mod12(wanted + by)) && std::abs(wanted + by - key) >= 3 && std::abs(wanted + by - key) <= 10) return wanted + by;
    return wanted;
}

int write(Project& p, const Heard& heard, const Options& o) {
    // What is sung in each clip, and the chords below. A clip whose notes were corrected is sung as corrected
    struct Source { Clip clip; std::vector<VoiceNote> notes; std::vector<std::vector<int>> chords; float tuning = 0; };
    std::vector<Source> sources;
    std::vector<voice::Sung> all;
    const int bar = p.meter.barTicks();
    for (const int id : o.clips) {
        const Clip* c = p.clip(id);
        const auto file = c && c->type == ClipType::Audio ? heard.find(c->audioPath) : heard.end();
        if (file == heard.end()) continue;
        Source s { *c, c->voice, {}, 0 };
        if (s.notes.empty()) for (const auto& n : file->second) s.notes.push_back({ n.from, n.to, n.pitch, n.pitch, 0 });
        if (s.notes.empty()) continue;
        // How far from the keys the whole recording is, a guitar tuned by ear for example
        double x = 0, y = 0;
        for (const VoiceNote& n : s.notes) { const double a = 2 * M_PI * double(n.target + c->pitch); x += std::cos(a) * (n.to - n.from); y += std::sin(a) * (n.to - n.from); }
        s.tuning = float(std::atan2(y, x) / (2 * M_PI));
        Clip around;
        around.track = c->track;
        around.start = c->start / bar * bar;
        around.length = c->start + c->length - around.start;
        const int four = noteedits::lengthInFour(around.length, bar);
        const auto spans = songwriter::findChords(noteedits::toFour(arranging::notesAround(p, around, true), bar), four);
        std::vector<double> middle;
        for (const VoiceNote& n : s.notes) middle.push_back((n.from + n.to) / 2);
        for (size_t i = 0; i < s.notes.size(); ++i) {
            std::vector<int> chord;
            Clip whole = *c;        // also what is not heard, in case the clip is made longer
            whole.start = 0; whole.offset = 0; whole.length = 1 << 28;
            const auto at = warp::placesOf(whole, { middle[i] }, p.tempoAt(c->start));
            if (!at.empty()) {
                const int tick = int(at.front()) - c->offset + c->start - around.start;
                if (tick >= 0) {
                    const int place = tick / bar * TICKS_PER_BAR + std::min(tick % bar, TICKS_PER_BAR - 1);
                    for (const auto& k : spans) if (place >= k.start && place < k.start + k.length) chord = k.keys;
                }
            }
            s.chords.push_back(std::move(chord));
            const VoiceNote& n = s.notes[i];
            all.push_back({ n.from, n.to, n.target + c->pitch - s.tuning, 0.8f });
        }
        sources.push_back(std::move(s));
    }
    if (sources.empty() || o.parts.empty()) return 0;
    const Track* lead = p.track(sources.front().clip.track);
    if (!lead) return 0;
    const Track model = *lead;
    const int place = p.trackNumber(model.id);          // of the track after it, from 0
    const int next = place > 0 && place < int(p.tracks.size()) ? p.tracks[size_t(place)].id : 0;
    const auto scale = keyOf(p, all);

    // Nobody sings twice at the same moment, nor exactly as high
    static constexpr float LATE[] = { 14, 21, 9, 18, 25, 12, 23 }, CENTS[] = { 0.04f, -0.05f, 0.06f, -0.03f, 0.05f, -0.07f, 0.07f }, SIDE[] = { -0.45f, 0.45f, -0.7f, 0.7f, 0.25f, -0.9f, 0.9f };
    std::vector<int> added;
    for (const int which : o.parts) {
        if (which < 0 || which >= int(parts().size())) continue;
        const Part& part = parts()[size_t(which)];
        for (int turn = 0; turn < (part.twice ? 2 : 1); ++turn) {
            const size_t n = added.size() % std::size(LATE);
            Track t = model;
            t.id = p.newId();
            t.name = p.uniqueTrackName(QStringLiteral("%1 (%2)").arg(model.name, QString::fromLatin1(part.name).toLower()));
            t.volume = model.volume * 0.72f;        // about 6 dB below
            t.pan = part.twice ? (turn ? 0.85f : -0.85f) : std::abs(part.degrees) == 7 ? 0.f : SIDE[n];
            t.delay = std::clamp(model.delay + LATE[n], -Track::MAX_DELAY, Track::MAX_DELAY);
            t.muted = t.solo = false;
            t.source = 0;           // nothing more is recorded on it
            t.frozen.clear();
            t.frozenKey.clear();
            t.automation.clear();
            for (EffectSlot& e : t.effects) e.uid = p.newId();
            p.insertTrack(int(p.tracks.size()), t);
            added.push_back(t.id);
            for (const Source& s : sources) {
                Clip c = s.clip;
                c.id = p.newId();
                c.track = t.id;
                c.name.clear();
                c.voice = s.notes;
                for (size_t i = 0; i < c.voice.size(); ++i) {
                    VoiceNote& v = c.voice[i];
                    const float sung = v.target + s.clip.pitch - s.tuning;
                    const int key = int(std::lround(sung));
                    // In tune, whatever the singer did; the double keeps a little of it
                    v.target = float(along(key, part.degrees, scale, s.chords[i])) + (part.twice ? (sung - float(key)) * 0.5f : 0.f) + s.tuning - s.clip.pitch + CENTS[n];
                    v.steady = std::max(v.steady, 0.3f);
                }
                p.clips.push_back(std::move(c));
            }
        }
    }
    if (added.empty()) return 0;
    int out = added.front();
    if (added.size() > 1) {
        out = groups::create(p, added, QStringLiteral("Backing vocals"));
        if (!groups::groupOf(p, model.id)) p.track(out)->output = model.output;
    }
    if (next && next != out && p.track(next)) groups::move(p, out, next);
    ++p.structureVersion;
    return out;
}

} // namespace halfstar::choir
