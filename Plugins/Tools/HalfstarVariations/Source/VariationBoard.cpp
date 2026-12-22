#include "VariationBoard.h"
#include "core/App.h"
#include "core/Arranging.h"
#include "core/ClipEditing.h"
#include "core/Pads.h"
#include "core/Section.h"

#include <algorithm>

namespace halfstar {

VariationBoard::VariationBoard(QObject* parent) : QObject(parent) {
    // Somebody undoes, saves or opens another project: these are not the notes of the user yet
    auto& a = App::get();
    connect(&a, &App::finishEdits, this, &VariationBoard::cancel);
    connect(&a, &App::projectReplaced, this, [this] { if (m_open) { m_open = false; emit closeRequested(); } });
}

QVariantList VariationBoard::tracks() const {
    QVariantList out;
    for (const Target& t : m_targets) out << QVariantMap { { "id", t.track }, { "name", t.name }, { "color", t.color }, { "on", t.on }, { "changes", t.changes } };
    return out;
}

void VariationBoard::start() {
    if (m_open) return;
    auto& a = App::get();
    m_targets.clear();
    m_sources.clear();
    {
        auto g = a.project().lock();
        Project& p = a.project();
        for (const Track& t : p.tracks) {
            const auto clips = section::clips(p, t.id);
            const bool plays = std::any_of(clips.begin(), clips.end(), [&](const auto& c) { const Pattern* pat = p.pattern(c.patternId); return pat && !pat->notes.empty(); });
            if (plays) m_targets.push_back({ t.id, t.name, t.color, t.id == a.selectedTrack(), 0 });
        }
        if (!m_targets.empty()) {
            m_place = section::text(p);
            m_clips.clear();
            m_patterns.clear();
            m_made.clear();
            const int first = p.nextId;
            const int from = p.loopStart, to = from + section::length(p);
            // These bars get clips and notes of their own: the rest of the song does not change
            std::vector<int> ids;
            for (size_t i = 0; i < p.clips.size(); ++i) {
                const Clip& c = p.clips[i];
                if (c.type != ClipType::Notes || c.start >= to || c.start + c.length <= from) continue;
                ids.push_back(c.id);
                m_clips.push_back({ i, c });
                const Pattern* pat = p.pattern(c.patternId);
                if (pat && std::none_of(m_patterns.begin(), m_patterns.end(), [&](const Pattern& o) { return o.id == pat->id; })) m_patterns.push_back(*pat);
            }
            for (int& id : ids) { if (const int right = clips::split(p, id, from)) id = right; clips::split(p, id, to); }
            for (const int id : ids) {
                p.makeUnique(id);
                Clip* c = p.clip(id);
                Pattern* pat = c ? p.pattern(c->patternId) : nullptr;
                const Track* t = c ? p.track(c->track) : nullptr;
                if (!pat || !t || pat->notes.empty() || std::none_of(m_targets.begin(), m_targets.end(), [&](const Target& x) { return x.track == t->id; })) continue;
                // A pattern that repeats is written out, to change one of its repeats without the others
                section::unroll(*pat, c->offset + c->length);
                const bool drums = pads::is(*t) || !arranging::drumRole(*t).isEmpty();
                m_sources[pat->id] = { t->id, pat->notes, { drums, p.scaleRoot, p.scale, p.meter.barTicks(), pat->length, drums ? std::vector<Note> {} : arranging::notesAround(p, *c, true) } };
            }
            for (const Clip& c : p.clips) if (c.id >= first) m_made.insert(c.id);
            ++p.structureVersion;
        }
    }
    if (m_targets.empty()) { emit a.statusMessage(QStringLiteral("There are no notes in the loop section. Put it on the bars that should be a little different.")); return; }
    if (std::none_of(m_targets.begin(), m_targets.end(), [](const Target& t) { return t.on; })) m_targets.front().on = true;
    m_open = true;
    m_step = a.historyIndex();
    m_seed = 1;
    hear();
    emit openRequested();
}

void VariationBoard::hear() {
    if (!m_open) return;
    auto& a = App::get();
    {
        auto g = a.project().lock();
        for (Target& t : m_targets) t.changes = 0;
        for (const auto& [id, source] : m_sources) {
            Pattern* pat = a.project().pattern(id);
            const auto target = std::find_if(m_targets.begin(), m_targets.end(), [&s = source](const Target& t) { return t.track == s.track; });
            if (!pat || target == m_targets.end()) continue;
            pat->notes = target->on ? variations::vary(source.notes, source.music, float(m_amount), unsigned(m_seed * 131 + source.track)) : source.notes;
            for (const Note& n : pat->notes) target->changes += std::find(source.notes.begin(), source.notes.end(), n) == source.notes.end();
        }
    }
    emit a.notesChanged(0);
    emit changed();
}

void VariationBoard::another(int by) { m_seed = std::max(1, m_seed + by); hear(); }
void VariationBoard::setAmount(double x) { m_amount = std::clamp(x, 0.0, 1.0); hear(); }

void VariationBoard::toggleTrack(int track) {
    for (Target& t : m_targets) if (t.track == track) t.on = !t.on;
    hear();
}

void VariationBoard::accept() {
    if (!m_open) return;
    m_open = false;
    m_sources.clear();
    App::get().notifyChanged(true);
    App::get().commit(QStringLiteral("Variation"));
    emit closeRequested();
}

void VariationBoard::cancel() {
    if (!m_open) return;
    m_open = false;
    m_sources.clear();
    auto& a = App::get();
    {
        auto g = a.project().lock();
        Project& p = a.project();
        std::erase_if(p.clips, [&](const Clip& c) { return m_made.count(c.id) || std::any_of(m_clips.begin(), m_clips.end(), [&](const auto& o) { return o.second.id == c.id; }); });
        for (const auto& [place, c] : m_clips) p.clips.insert(p.clips.begin() + std::ptrdiff_t(std::min(place, p.clips.size())), c);
        for (const Pattern& before : m_patterns) if (Pattern* pat = p.pattern(before.id)) *pat = before; else p.patterns.push_back(before);
        p.removeUnusedPatterns();
        ++p.structureVersion;
    }
    a.notifyChanged(true);
    // A step that was made meanwhile holds the notes of the variation
    if (a.historyIndex() != m_step) a.commit(QStringLiteral("Variation taken back"));
    emit closeRequested();
}

} // namespace halfstar
