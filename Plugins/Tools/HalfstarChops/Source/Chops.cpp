#include "Chops.h"
#include "Songwriter.h"
#include "core/Arranging.h"
#include "core/NoteEdits.h"
#include "core/Sampling.h"
#include "core/Section.h"

#include <algorithm>
#include <cmath>

namespace halfstar::chops {

std::vector<Chop> find(const voice::Contour& c, double from, double to, size_t most) {
    constexpr double SHORTEST = 0.12, LONGEST = 1.2, CONSONANT = 0.05;
    struct Rated { Chop chop; double score; };
    std::vector<Rated> all;
    double before = 0;          // where the syllable before ends
    for (const voice::Sung& n : voice::notes(c)) {
        const double start = std::max({ before, from, n.from - CONSONANT }), end = std::min({ n.to + 0.02, to, n.from + LONGEST });
        before = n.to;
        if (n.from < from || end - n.from < SHORTEST) continue;
        // How much of it stays on its note
        int looks = 0, steady = 0;
        double level = 0;
        for (size_t i = size_t(n.from / voice::STEP); i < c.pitch.size() && double(i) * voice::STEP < end; ++i) {
            ++looks;
            steady += c.pitch[i] > 0 && std::abs(c.pitch[i] - n.pitch) < 0.6f;
            level += i < c.level.size() ? c.level[i] : 0;
        }
        if (!looks || steady * 2 < looks) continue;
        all.push_back({ { start, end, n.pitch }, double(steady) / looks * std::min(0.5, end - n.from) * std::sqrt(std::max(1e-9, level / looks)) });
    }
    std::sort(all.begin(), all.end(), [](const Rated& a, const Rated& b) { return a.score > b.score; });
    if (all.size() > most) all.resize(most);
    std::sort(all.begin(), all.end(), [](const Rated& a, const Rated& b) { return a.chop.from < b.chop.from; });
    std::vector<Chop> out;
    for (const Rated& r : all) out.push_back(r.chop);
    return out;
}

int write(Project& p, const QString& name, const QString& file, float pitch, const Options& o) {
    using namespace SamplerP;
    Track& t = p.addTrack(TrackKind::Instrument, InstrumentType::Sampler, p.uniqueTrackName(name));
    const int id = t.id;
    t.params = defaultValues(instrumentParams(InstrumentType::Sampler));
    sampling::setSound(t, file);
    const int root = std::clamp(int(std::lround(pitch)), 24, 96);
    t.params[RootKey] = float(root);
    t.params[Fine] = std::clamp((float(root) - pitch) * 100, -100.f, 100.f);
    t.params[OneShot] = 0;
    t.params[CutItself] = 1;        // one mouth
    t.params[Attack] = 0.003f;
    t.params[Release] = 0.08f;
    if (o.hold) { t.params[Loop] = 2; t.params[LoopStart] = 0.45f; t.params[Crossfade] = 0.03f; }
    t.volume = 0.7f;

    const int length = section::length(p), bar = p.meter.barTicks();
    const Clip clip = p.addNoteClip(id, p.loopStart, length, length);
    const int four = noteedits::lengthInFour(length, bar);
    const songwriter::Key key(p.scaleRoot, p.scale, true);
    const auto chords = songwriter::findChords(noteedits::toFour(arranging::notesAround(p, clip, true), bar), four);
    auto notes = noteedits::fromFour(songwriter::writeMelody(songwriter::MelodyStyle(std::clamp(o.style, 0, int(songwriter::MelodyStyle::Count) - 1)), chords, key, four, o.seed), bar);
    std::erase_if(notes, [&](const Note& n) { return n.start >= length; });
    // In the octave where the voice is itself
    double middle = 0;
    for (const Note& n : notes) middle += double(n.key) / double(notes.size());
    const int by = notes.empty() ? 0 : int(std::lround((root - middle) / 12)) * 12;
    for (Note& n : notes) { n.key = std::clamp(n.key + by, 0, 127); n.length = std::min(n.length, length - n.start); }
    if (Pattern* pat = p.pattern(clip.patternId)) pat->notes = std::move(notes);
    ++p.structureVersion;
    return id;
}

} // namespace halfstar::chops
