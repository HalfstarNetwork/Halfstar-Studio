#include "FeelBoard.h"
#include "audio/Sample.h"
#include "core/App.h"
#include "core/Arranging.h"
#include "core/Pads.h"
#include "core/Section.h"
#include "core/StepTools.h"

#include <QFileInfo>
#include <algorithm>

namespace halfstar {

FeelBoard::FeelBoard(QString file, QObject* parent) : QObject(parent), m_file(std::move(file)) {
    // Somebody undoes, saves or opens another project: these are not the notes of the user yet
    auto& a = App::get();
    connect(&a, &App::finishEdits, this, &FeelBoard::cancel);
    connect(&a, &App::projectReplaced, this, [this] { if (m_open) { m_open = false; m_before.clear(); emit closeRequested(); } });
}

QStringList FeelBoard::sources() const {
    QStringList out;
    for (const Source& s : m_sources) out << (s.kind == Kind::Song ? QStringLiteral("From “%1”").arg(s.feel.name) : s.feel.name);
    return out;
}

QVariantList FeelBoard::steps() const {
    QVariantList out;
    if (const Source* s = at())
        for (int i = 0; i < s->feel.steps(); ++i) out << QVariantMap { { "late", s->feel.late[size_t(i)] / float(steps::MOST_OFF) }, { "loud", s->feel.loud[size_t(i)] } };
    return out;
}

QVariantList FeelBoard::tracks() const {
    QVariantList out;
    for (const Target& t : m_targets) out << QVariantMap { { "id", t.track }, { "name", t.name }, { "color", t.color }, { "on", t.on } };
    return out;
}

// What the window shows. clip: a recording whose feel is wanted, 0 for none. false: there is nothing to change
bool FeelBoard::read(int clip) {
    auto& a = App::get();
    struct Heard { QString name; std::vector<feel::Hit> hits; std::vector<Clip> clips; double bpm; int from, length; };
    std::vector<Heard> played;
    int bar = TICKS_PER_BAR;
    m_sources.clear();
    m_targets.clear();
    m_before.clear();
    m_patterns.clear();
    for (const auto& f : feel::known()) m_sources.push_back({ Kind::Known, f });
    for (auto& f : feel::load(m_file)) m_sources.push_back({ Kind::Mine, std::move(f) });
    {
        auto g = a.project().lock();
        const Project& p = a.project();
        bar = p.meter.barTicks();
        const int from = p.loopStart, to = from + section::length(p);
        if (const Clip* c = clip ? a.project().clip(clip) : nullptr)
            played.push_back({ c->name.isEmpty() ? QFileInfo(c->audioPath).completeBaseName() : c->name, {}, { *c }, p.tempoAt(c->start), c->start / bar * bar, c->length });
        for (const Track& t : p.tracks) {
            if (t.kind == TrackKind::Audio) {
                Heard h { t.name, {}, {}, p.tempoAt(from), from, to - from };
                for (const Clip& c : p.clips) if (c.type == ClipType::Audio && c.track == t.id && !c.muted && c.start < to && c.start + c.length > from) h.clips.push_back(c);
                if (!h.clips.empty()) played.push_back(std::move(h));
                continue;
            }
            if (!t.isInstrument()) continue;
            for (const auto& c : section::clips(p, t.id))
                if (const Pattern* pat = p.pattern(c.patternId); pat && !pat->notes.empty()) {
                    const Clip* shown = a.project().clip(c.clip);
                    m_before.try_emplace(pat->id, *pat, shown ? shown->start - shown->offset - from : 0);
                    m_patterns[t.id].insert(pat->id);
                }
            if (!m_patterns.count(t.id)) continue;
            played.push_back({ t.name, feel::hitsOf(p, t.id, from, to), {}, p.bpm, from, to - from });
            const bool drums = pads::is(t) || !arranging::drumRole(t).isEmpty();
            m_targets.push_back({ t.id, t.name, t.color, drums || t.id == a.selectedTrack() });
        }
    }
    if (m_targets.empty()) return false;
    for (Heard& h : played) {
        for (const Clip& c : h.clips)
            if (const SamplePtr s = SampleCache::instance().get(c.audioPath)) {
                const auto hits = feel::hitsOf(c, *s, h.bpm);
                h.hits.insert(h.hits.end(), hits.begin(), hits.end());
            }
        feel::Feel f = feel::fromHits(h.hits, h.from, h.length, bar);
        f.name = h.name;
        if (f.steps()) m_sources.push_back({ Kind::Song, std::move(f) });
        else if (!h.clips.empty() && clip && h.clips.front().id == clip) return false;
    }
    if (std::none_of(m_targets.begin(), m_targets.end(), [](const Target& t) { return t.on; })) m_targets.front().on = true;
    return true;
}

void FeelBoard::start() {
    if (m_open) return;
    if (!read(0)) { emit App::get().statusMessage(QStringLiteral("There are no notes in the loop section yet.")); return; }
    m_source = 2;
    m_open = true;
    hear();
    emit openRequested();
}

void FeelBoard::startFromClip() {
    if (m_open) return;
    auto& a = App::get();
    const int clip = a.selectedClip();
    {
        auto g = a.project().lock();
        const Clip* c = a.project().clip(clip);
        if (!c || c->type != ClipType::Audio) { g.unlock(); emit a.statusMessage(QStringLiteral("Click an audio clip in the Arrangement first.")); return; }
    }
    if (!read(clip)) {
        emit a.statusMessage(m_targets.empty() ? QStringLiteral("There are no notes in the loop section to give this feel to.")
                                               : QStringLiteral("No regular hits were heard in this clip. It works with drums, a guitar, a percussion."));
        return;
    }
    // The clip comes first among what is in the song
    m_source = int(std::find_if(m_sources.begin(), m_sources.end(), [](const Source& s) { return s.kind == Kind::Song; }) - m_sources.begin());
    m_open = true;
    hear();
    emit openRequested();
}

void FeelBoard::putBack() {
    auto g = App::get().project().lock();
    for (const auto& [id, before] : m_before) if (Pattern* pat = App::get().project().pattern(id)) *pat = before.first;
}

void FeelBoard::hear() {
    const Source* from = at();
    if (!m_open || !from) return;
    auto& a = App::get();
    {
        auto g = a.project().lock();
        for (const auto& [id, before] : m_before) if (Pattern* pat = a.project().pattern(id)) *pat = before.first;
        std::set<int> chosen;
        for (const Target& t : m_targets) if (t.on) chosen.insert(m_patterns[t.track].begin(), m_patterns[t.track].end());
        for (const int id : chosen) if (Pattern* pat = a.project().pattern(id)) feel::apply(*pat, m_before.at(id).second, from->feel, float(m_timing), float(m_accents));
    }
    for (const auto& [id, before] : m_before) emit a.notesChanged(id);
    emit changed();
}

void FeelBoard::setSource(int i) { if (i >= 0 && i < int(m_sources.size())) { m_source = i; hear(); } }
void FeelBoard::setTiming(double t) { m_timing = std::clamp(t, 0.0, 1.0); hear(); }
void FeelBoard::setAccents(double x) { m_accents = std::clamp(x, 0.0, 1.0); hear(); }

void FeelBoard::toggleTrack(int track) {
    for (Target& t : m_targets) if (t.track == track) t.on = !t.on;
    hear();
}

void FeelBoard::keep(const QString& name) {
    const Source* s = at();
    if (!s || name.trimmed().isEmpty()) return;
    feel::Feel mine = s->feel;
    mine.name = name.trimmed();
    auto all = feel::load(m_file);
    std::erase_if(all, [&](const feel::Feel& f) { return f.name == mine.name; });
    all.push_back(mine);
    auto& a = App::get();
    if (!feel::save(m_file, all)) { emit a.statusMessage(QStringLiteral("The feel could not be written on the disk.")); return; }
    std::erase_if(m_sources, [&](const Source& x) { return x.kind == Kind::Mine && x.feel.name == mine.name; });
    const auto place = std::find_if(m_sources.begin(), m_sources.end(), [](const Source& x) { return x.kind == Kind::Song; });
    m_source = int(m_sources.insert(place, { Kind::Mine, mine }) - m_sources.begin());
    hear();
}

void FeelBoard::forget() {
    if (!mine()) return;
    const QString name = at()->feel.name;
    auto all = feel::load(m_file);
    std::erase_if(all, [&](const feel::Feel& f) { return f.name == name; });
    feel::save(m_file, all);
    m_sources.erase(m_sources.begin() + m_source);
    m_source = 0;
    hear();
}

void FeelBoard::accept() {
    if (!m_open || !at()) return;
    const QString name = at()->feel.name;
    m_open = false;                     // the notes stay as they are heard
    m_before.clear();
    App::get().notifyChanged(false);
    App::get().commit(QStringLiteral("Feel: %1").arg(name));
    emit closeRequested();
}

void FeelBoard::cancel() {
    if (!m_open) return;
    putBack();
    m_open = false;
    for (const auto& [id, before] : m_before) emit App::get().notesChanged(id);
    m_before.clear();
    App::get().commit(QStringLiteral("Feel taken back"));  // only when something else was done meanwhile
    emit closeRequested();
}

} // namespace halfstar
