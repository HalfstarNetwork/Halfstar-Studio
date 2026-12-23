// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#include "ScoreView.h"
#include "ImportScore.h"
#include "MusicFont.h"
#include "MusicXml.h"
#include "core/App.h"
#include "core/Pads.h"
#include "core/PluginOptions.h"
#include "core/Section.h"
#include "ui/TrackActions.h"
#include "ui/widgets/Meter.h"

#include <QCursor>
#include <QDir>
#include <QFileDialog>
#include <QKeyEvent>
#include <QMenu>
#include <QMessageBox>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>
#include <QRegularExpression>
#include <QSettings>
#include <QTimer>
#include <algorithm>
#include <cmath>

namespace halfstar::score {

static constexpr double kGap = 18;          // pixels around the sheets
static const QRectF kAnywhere(0, 0, 1e4, 1e4);     // the whole of a page
static constexpr int kSmallest[] = { 48, 24, 12 };

ScoreView::ScoreView(QQuickItem* parent) : CanvasItem(parent) {
    auto& a = App::get();
    QSettings s;
    m_all = s.value("score/allTracks", false).toBool();
    m_song = s.value("score/wholeSong", false).toBool();
    m_smallest = std::clamp(s.value("score/smallest", 1).toInt(), 0, 2);
    m_chords = s.value("score/chords", false).toBool();
    m_words = s.value("score/words", true).toBool();
    m_sections = s.value("score/sections", true).toBool();
    m_names = Engraver::Names(std::clamp(s.value("score/names", 0).toInt(), 0, 2));
    connect(&a, &App::projectChanged, this, &ScoreView::rebuild);
    connect(&a, &App::notesChanged, this, &ScoreView::rebuild);
    connect(&a, &App::clipSelected, this, &ScoreView::rebuild);
    connect(&a, &App::trackSelected, this, [this] { if (!m_all) select({}); rebuild(); });
    connect(&a, &App::projectReplaced, this, [this] { m_caret = 0; select({}); rebuild(); });
    connect(&a, &App::notePlayed, this, &ScoreView::played);
    connect(&UiClock::instance(), &UiClock::tick, this, [this] { if (isVisible()) follow(); });
    connect(this, &CanvasItem::scrollChanged, this, &ScoreView::follow);
    rebuild();
}

// ---------------------------------------------------------------------------
// What is shown
// ---------------------------------------------------------------------------
Score ScoreView::readScore(bool song) const {
    auto& a = App::get();
    const Project& p = a.project();
    std::vector<int> tracks;
    if (m_all) { for (const Track& t : p.tracks) if (t.isInstrument()) tracks.push_back(t.id); }
    else if (const Track* t = p.track(a.selectedTrack()); t && t->isInstrument()) tracks.push_back(t->id);
    if (tracks.empty()) return {};
    Options o;
    o.smallest = kSmallest[m_smallest];
    o.chords = m_chords;
    o.sections = m_sections;
    if (m_words && std::any_of(p.lyrics.begin(), p.lyrics.end(), [](const LyricLine& l) { return l.sung(); })) {
        // Of several tracks, the one that is called a voice, or else the selected one
        static const QRegularExpression voice(QStringLiteral("voice|voix|vocal|chant|sing|lead|melod|mélod"), QRegularExpression::CaseInsensitiveOption);
        for (const int id : tracks) if (const Track* t = p.track(id); t && !isPercussion(*t) && (id == a.selectedTrack() || !o.words)) o.words = id;
        if (tracks.size() > 1) for (const int id : tracks) if (const Track* t = p.track(id); t && !isPercussion(*t) && t->name.contains(voice)) { o.words = id; break; }
    }
    o.staves = m_all ? StaffChoice::Auto : StaffChoice(m_staves);
    const int start = song ? 0 : p.loopStart;
    const int bars = song ? std::max(4, p.songLengthTicks() / p.meter.barTicks()) : section::length(p) / p.meter.barTicks();
    return read(p, tracks, start, std::min(bars, 512), o);
}

Heading ScoreView::heading() const {
    auto& p = App::get().project();
    Heading h;
    h.title = p.title;
    if (!m_all) if (const Track* t = p.track(App::get().selectedTrack())) {
        h.subtitle = t->name;
        for (const Reader& r : readers()) if (r.written == t->written && r.written % 12) h.subtitle += QStringLiteral(" (in %1)").arg(QString::fromUtf8(r.name).section(QLatin1Char(':'), 0, 0));
    }
    h.composer = pluginOption(QStringLiteral("HalfstarScore"), QStringLiteral("composer")).toString();
    return h;
}

void ScoreView::rebuild() {
    m_stale = !isVisible();             // not in sight: once, when it is shown
    if (m_stale) return;
    {
        auto g = App::get().project().lock();
        m_engraver.lay(readScore(m_song), heading(), m_names);
        // Undo, or somebody else, may have taken notes away
        std::erase_if(m_selection, [&](const Source& s) {
            const Clip* c = App::get().project().clip(s.clip);
            const Pattern* p = c ? App::get().project().pattern(c->patternId) : nullptr;
            return !p || s.index >= int(p->notes.size());
        });
    }
    m_caret = std::clamp(m_caret, 0, std::max(0, m_engraver.score().bars * m_engraver.score().barTicks() - 1));
    m_hover = {};
    contentChanged();
    emit scoreChanged();
    emit selectionChanged();
}

QSize ScoreView::contentSize() const {
    return { int(Engraver::SHEET_W * m_px + 2 * kGap), int(m_engraver.pages() * (Engraver::SHEET_H * m_px + kGap) + kGap) };
}

QPointF ScoreView::pageCorner(int page) const {
    return { std::max(kGap, (width() - Engraver::SHEET_W * m_px) / 2), kGap + page * (Engraver::SHEET_H * m_px + kGap) };
}
QPointF ScoreView::onPage(const QPointF& content, int* page) const {
    *page = std::clamp(int((content.y() - kGap / 2) / (Engraver::SHEET_H * m_px + kGap)), 0, std::max(0, m_engraver.pages() - 1));
    return (content - pageCorner(*page)) / space();
}
QPointF ScoreView::contentOf(int page, const QPointF& spaces) const { return pageCorner(page) + spaces * space(); }

void ScoreView::zoomed(Qt::Orientation) {
    const double k = m_px / m_before, middle = height() / 2;
    m_before = m_px;
    contentChanged();
    setScrollY((scrollY + middle) * k - middle);
}
void ScoreView::zoomToFit() {
    if (width() < 100) return;
    m_px = std::clamp((width() - 2 * kGap - 10) / Engraver::SHEET_W, 3.5, 11.0);
    zoomed(Qt::Horizontal);
    emit zoomChanged();
}
void ScoreView::itemChange(ItemChange change, const ItemChangeData& data) {
    CanvasItem::itemChange(change, data);
    if (change == ItemVisibleHasChanged && data.boolValue && m_stale) rebuild();
}
void ScoreView::componentComplete() { CanvasItem::componentComplete(); }
void ScoreView::geometryChange(const QRectF& n, const QRectF& o) {
    CanvasItem::geometryChange(n, o);
    if (!m_fitted && n.width() > 300) { m_fitted = true; zoomToFit(); setScrollY(0); }
}

QString ScoreView::headerText() const {
    auto& a = App::get();
    auto g = a.project().lock();
    if (m_all) return QStringLiteral("All tracks");
    const Track* t = a.project().track(a.selectedTrack());
    return t && t->isInstrument() ? t->name : QStringLiteral("No instrument");
}
int ScoreView::scaleRoot() const { auto& p = App::get().project(); auto g = p.lock(); return p.scaleRoot; }
int ScoreView::scaleIndex() const { auto& p = App::get().project(); auto g = p.lock(); return int(p.scale); }
QStringList ScoreView::rootNames() const { return { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }; }
QStringList ScoreView::scaleNames() const {
    QStringList l;
    for (int i = 0; i < int(ScaleType::Count); ++i) l << (i ? scaleName(ScaleType(i)) : QStringLiteral("No key"));
    return l;
}
void ScoreView::setScale(int root, int scale) {
    auto& a = App::get();
    { auto g = a.project().lock(); a.project().scaleRoot = std::clamp(root, 0, 11); a.project().scale = ScaleType(std::clamp(scale, 0, int(ScaleType::Count) - 1)); }
    a.commit(QStringLiteral("Key"));
    emit a.projectChanged();
}

// ---------------------------------------------------------------------------
// Tools
// ---------------------------------------------------------------------------
void ScoreView::setDuration(int base) {
    if (base != 1 && base != 2 && base != 4 && base != 8 && base != 16 && base != 32) return;
    m_duration = base;
    if (base == 1 || base == 2) m_triplet = false;
    if (base == 32) m_dotted = m_triplet = false;
    if (base == 32 && m_smallest < 2) setSmallest(2);
    emit toolsChanged();
    lengthenSelected();
}
void ScoreView::setDotted(bool on) { m_dotted = on && m_duration != 32; if (m_dotted) m_triplet = false; emit toolsChanged(); lengthenSelected(); }
void ScoreView::setTriplet(bool on) {
    m_triplet = on;
    if (on) { m_dotted = false; if (m_duration < 4 || m_duration > 16) m_duration = 8; }
    emit toolsChanged();
    lengthenSelected();
}
void ScoreView::setAccidental(int a) {
    m_accidental = m_accidental == a ? 0 : a;
    if (!m_selection.empty() && m_accidental) {
        // On notes that are there: this line, with that sign
        const int sign = m_accidental;
        m_accidental = 0;
        edit(QStringLiteral("Accidental"), [&](Project& p) {
            eachSelected(p, [&](Note& n, const Clip& c) {
                const Part& part = partOf(c.track);
                const Spelling s = spell(n.key + c.transpose + part.written, part.fifths);
                n.key = std::clamp(soundOf(s.diatonic, sign == 1 ? 1 : sign == 2 ? -1 : 0) - part.written - c.transpose, 0, 127);
            });
            return true;
        });
    }
    emit toolsChanged();
}
void ScoreView::setKeyboard(bool on) { m_keyboard = on; emit toolsChanged(); update(); if (on) { select({}); showCaret(); forceActiveFocus(); } }
void ScoreView::setAllTracks(bool on) { if (on == m_all) return; m_all = on; QSettings().setValue("score/allTracks", on); select({}); emit optionsChanged(); rebuild(); }
void ScoreView::setWholeSong(bool on) {
    if (on == m_song) return;
    int start;
    { auto g = App::get().project().lock(); start = App::get().project().loopStart; }
    m_song = on;
    m_caret = std::max(0, m_caret + (on ? start : -start));
    QSettings().setValue("score/wholeSong", on);
    emit optionsChanged();
    rebuild();
}
void ScoreView::setStaves(int s) { m_staves = std::clamp(s, 0, 3); emit optionsChanged(); rebuild(); }
void ScoreView::setSmallest(int s) { m_smallest = std::clamp(s, 0, 2); QSettings().setValue("score/smallest", m_smallest); emit optionsChanged(); rebuild(); }

const Part& ScoreView::partOf(int track) const {
    static const Part none;
    for (const Part& p : m_engraver.score().parts) if (p.track == track) return p;
    return none;
}

void ScoreView::setWritten(int semitones) {
    auto& a = App::get();
    const int track = a.selectedTrack();
    edit(QStringLiteral("Written for another instrument"), [&](Project& p) {
        Track* t = p.track(track);
        if (!t || !t->isInstrument() || t->written == semitones) return false;
        t->written = std::clamp(semitones, -36, 36);
        return true;
    });
    rebuild();
}

// ---------------------------------------------------------------------------
// From a place on the paper to a note
// ---------------------------------------------------------------------------
int ScoreView::grid() const {
    if (m_triplet) return valueTicks() >= 32 ? 32 : 16;
    return std::clamp(valueTicks() % 48 ? (valueTicks() % 24 ? 12 : 24) : 48, kSmallest[m_smallest], 48);
}

int ScoreView::snapped(const Engraver::Place& place) const {
    if (place.onColumn) return int(place.tick);
    const int begin = place.bar * m_engraver.score().barTicks(), g = grid();
    return begin + std::clamp(int(std::lround((place.tick - begin) / g)) * g, 0, m_engraver.score().barTicks() - g);
}

int ScoreView::keyAt(int part, int staff, int line, int accidental) const {
    const Score& s = m_engraver.score();
    const Clef clef = s.parts[size_t(part)].staves[size_t(staff)].clef;
    if (clef == Clef::Percussion) {
        // The drum written nearest to this line
        auto& p = App::get().project();
        const Track* t = p.track(s.parts[size_t(part)].track);
        if (!t) return 60;
        if (!pads::is(*t)) return defaultKey(t->id);
        int best = pads::FIRST_KEY, nearest = 99;
        for (int i = 0; i < pads::COUNT; ++i) {
            if (pads::path(*t, i).isEmpty()) continue;
            const int far = std::abs(drumPlace(drumRole(*t, pads::keyOf(i)), 2 + i % 7).line - line);
            if (far < nearest) { nearest = far; best = pads::keyOf(i); }
        }
        return best;
    }
    const int diatonic = bottomLine(clef) + line;
    const int alter = accidental == 1 ? 1 : accidental == 2 ? -1 : accidental == 3 ? 0 : alterOf(diatonic, s.parts[size_t(part)].fifths);
    return std::clamp(soundOf(diatonic, alter) - s.parts[size_t(part)].written, 0, 127);
}
int ScoreView::keyFor(const Engraver::Place& place) const { return keyAt(place.part, place.staff, place.line, m_accidental); }

int ScoreView::clipFor(int track, int tick) {
    auto& a = App::get();
    const int at = m_engraver.score().start + tick;
    bool inside;
    int id = 0;
    {
        auto g = a.project().lock();
        Project& p = a.project();
        if (const Clip* c = p.noteClipAt(track, at)) return c->id;
        inside = at >= p.loopStart && at < p.loopStart + section::length(p);
        if (!inside) {
            // A new clip of one bar, not over its neighbours
            int from = at / m_engraver.score().barTicks() * m_engraver.score().barTicks(), to = from + m_engraver.score().barTicks();
            for (const Clip& c : p.clips) {
                if (c.type != ClipType::Notes || c.track != track) continue;
                if (c.start + c.length <= at) from = std::max(from, c.start + c.length);
                if (c.start > at) to = std::min(to, c.start);
            }
            id = p.addNoteClip(track, from, to - from, to - from).id;
        }
    }
    if (inside) return a.clipAtTick(track, at, true);
    a.notifyChanged(false);
    return id;
}

// ---------------------------------------------------------------------------
// Edits
// ---------------------------------------------------------------------------
void ScoreView::edit(const QString& label, const std::function<bool(Project&)>& fn) {
    auto& a = App::get();
    bool changed;
    { auto g = a.project().lock(); changed = fn(a.project()); }
    if (!changed) return;
    emit a.notesChanged(0);
    a.commit(label);
}

void ScoreView::eachSelected(Project& p, const std::function<void(Note&, const Clip&)>& fn) {
    std::set<std::pair<int, int>> done;     // linked clips share their notes
    for (const Source& s : m_selection) {
        const Clip* c = p.clip(s.clip);
        Pattern* pat = c ? p.pattern(c->patternId) : nullptr;
        if (pat && s.index < int(pat->notes.size()) && done.insert({ pat->id, s.index }).second) fn(pat->notes[size_t(s.index)], *c);
    }
}

std::vector<ScoreView::Picked> ScoreView::picked() const {
    std::vector<Picked> out;
    auto& p = App::get().project();
    auto g = p.lock();
    std::set<Source> seen;
    for (int page = 0; page < m_engraver.pages(); ++page)
        for (const auto* h : m_engraver.headsIn(page, kAnywhere)) {
            if (!m_selection.count(h->head.source) || h->head.tieIn || !seen.insert(h->head.source).second) continue;
            const Clip* c = p.clip(h->head.source.clip);
            const Pattern* pat = c ? p.pattern(c->patternId) : nullptr;
            if (pat && h->head.source.index < int(pat->notes.size()))
                out.push_back({ h->head.source, pat->notes[size_t(h->head.source.index)], h->head.track, h->head.line, h->tick });
        }
    return out;
}

void ScoreView::select(std::set<Source> s) {
    if (s == m_selection) return;
    m_selection = std::move(s);
    update();
    emit selectionChanged();
}

void ScoreView::hear(int track, int key) {
    auto& e = App::get().engine();
    if (e.isPlaying()) return;
    e.liveNote(track, key, 0.8f, true);
    QTimer::singleShot(260, &App::get(), [track, key] { App::get().engine().liveNote(track, key, 0.f, false); });
}

bool ScoreView::writeNote(int track, int part, int staff, int tick, int key, bool with, const QString& label, float velocity) {
    const int clip = clipFor(track, tick);
    if (!clip) return false;
    const int at = m_engraver.score().start + tick;
    const Clef clef = m_engraver.score().parts[size_t(part)].staves[size_t(staff)].clef;
    const bool two = m_engraver.score().parts[size_t(part)].staves.size() == 2;
    bool written = false;
    edit(label, [&](Project& p) {
        const Clip* c = p.clip(clip);
        Pattern* pat = c ? p.pattern(c->patternId) : nullptr;
        if (!pat) return false;
        const int period = std::max(TICKS_PER_STEP, pat->length), local = (((at - c->start + c->offset) % period) + period) % period;
        const auto here = [&](const Note& n) { return n.start < period && (!two || (n.key + c->transpose >= 60) == (staff == 0)); };
        Note n;
        n.start = local;
        n.key = std::clamp(key - c->transpose, 0, 127);
        n.length = std::min(valueTicks(), period - local);
        for (const Note& o : pat->notes) if (here(o) && o.start == local && o.key == n.key) return false;       // already there
        if (!with && clef != Clef::Percussion) {
            int next = period;
            const Note* chord = nullptr;
            for (const Note& o : pat->notes) {
                if (!here(o)) continue;
                if (std::abs(o.start - local) < 6) chord = &o;
                else if (o.start > local) next = std::min(next, o.start);
            }
            if (chord) { n.start = chord->start; n.length = chord->length; }       // one more note in a chord: as long as the others
            else {
                n.length = std::min(n.length, next - local);
                for (Note& o : pat->notes) if (here(o) && o.start < local && o.start + o.length > local) o.length = local - o.start;       // the note before makes room
            }
        }
        n.velocity = velocity;
        pat->notes.push_back(n);
        return written = true;
    });
    if (written) {
        hear(track, key);
        m_lastKey = key;
        select({});     // the tools are for the next note, not for this one
    }
    return written;
}

void ScoreView::removeSelected(const QString& label) {
    const auto gone = m_selection;
    m_selection.clear();
    edit(label, [&](Project& p) {
        std::map<int, std::set<int>> of;        // pattern: its notes
        for (const Source& s : gone) if (const Clip* c = p.clip(s.clip)) of[c->patternId].insert(s.index);
        for (const auto& [id, indices] : of)
            if (Pattern* pat = p.pattern(id)) for (auto it = indices.rbegin(); it != indices.rend(); ++it) if (*it < int(pat->notes.size())) pat->notes.erase(pat->notes.begin() + *it);
        return !of.empty();
    });
    emit selectionChanged();
}

void ScoreView::moveSelected(int semitones) {
    edit(QStringLiteral("Move notes"), [&](Project& p) { eachSelected(p, [&](Note& n, const Clip&) { n.key = std::clamp(n.key + semitones, 0, 127); }); return !m_selection.empty(); });
    if (const auto l = picked(); l.size() == 1) hear(l[0].track, l[0].note.key);
}

void ScoreView::lengthenSelected() {
    if (m_selection.empty()) return;
    const int length = valueTicks();
    edit(QStringLiteral("Length of notes"), [&](Project& p) { eachSelected(p, [&](Note& n, const Clip&) { n.length = length; }); return true; });
}

void ScoreView::setLoudness(double velocity) {
    edit(QStringLiteral("Dynamics"), [&](Project& p) { eachSelected(p, [&](Note& n, const Clip&) { n.velocity = float(velocity); }); return !m_selection.empty(); });
}

int ScoreView::marks() const {
    const auto notes = picked();
    int all = notes.empty() ? 0 : Note::AllMarks;
    // A slur ends on a note that does not have it
    int last = 0, first = INT_MAX;
    for (const Picked& n : notes) { last = std::max(last, n.tick); first = std::min(first, n.tick); }
    for (const Picked& n : notes) all &= n.note.marks | (n.tick == last && last > first ? Note::Slur : 0);
    return all;
}

void ScoreView::slur() {
    const auto notes = picked();
    if (notes.empty()) return;
    const bool on = !(marks() & Note::Slur);
    std::map<int, int> last, first;             // of each track
    for (const Picked& n : notes) {
        last[n.track] = std::max(last.count(n.track) ? last[n.track] : 0, n.tick);
        first[n.track] = std::min(first.count(n.track) ? first[n.track] : INT_MAX, n.tick);
    }
    edit(QStringLiteral("Slur"), [&](Project& p) {
        std::set<int> changed;
        for (const Picked& o : notes) {
            const Clip* c = p.clip(o.source.clip);
            Pattern* pat = c ? p.pattern(c->patternId) : nullptr;
            if (!pat || o.source.index >= int(pat->notes.size())) continue;
            Note& n = pat->notes[size_t(o.source.index)];
            if (on && o.tick == last[o.track] && last[o.track] > first[o.track]) continue;     // it ends here
            if (!on && n.marks & Note::Slur && n.length % 6 == 3) n.length -= 3;        // what it held over the next one
            n.marks = on ? n.marks | Note::Slur : n.marks & ~Note::Slur;
            changed.insert(c->patternId);
        }
        if (on) for (const int id : changed) breathe(p.pattern(id)->notes);
        return !changed.empty();
    });
}

void ScoreView::swell(int way) {
    const auto notes = picked();
    int first = INT_MAX, last = 0;
    for (const Picked& n : notes) { first = std::min(first, n.tick); last = std::max(last, n.tick); }
    if (notes.empty() || last <= first) { emit App::get().statusMessage(QStringLiteral("Select several notes, one after the other.")); return; }
    double from = 0;
    int count = 0;
    for (const Picked& n : notes) if (n.tick == first) { from += n.note.velocity; ++count; }
    from /= count;
    // Three steps of loudness, as far as there is room
    double to = from + way * 0.36;
    if (to > 1) { to = 1; from = std::min(from, 0.7); }
    if (to < 0.12) { to = 0.12; from = std::max(from, 0.42); }
    edit(way > 0 ? QStringLiteral("Louder and louder") : QStringLiteral("Softer and softer"), [&](Project& p) {
        for (const Picked& o : notes) {
            const Clip* c = p.clip(o.source.clip);
            Pattern* pat = c ? p.pattern(c->patternId) : nullptr;
            if (pat && o.source.index < int(pat->notes.size())) pat->notes[size_t(o.source.index)].velocity = float(from + (to - from) * double(o.tick - first) / double(last - first));
        }
        return true;
    });
}

void ScoreView::toggleMark(int mark) {
    const bool on = !(marks() & mark);
    edit(QStringLiteral("Articulation"), [&](Project& p) { eachSelected(p, [&](Note& n, const Clip&) { n.marks = on ? n.marks | mark : n.marks & ~mark; }); return !m_selection.empty(); });
}

void ScoreView::paste(const std::vector<Picked>& notes, int tick) {
    if (notes.empty()) return;
    int first = INT_MAX, left = 0;
    for (const Picked& n : notes) first = std::min(first, n.tick);
    std::vector<std::pair<int, const Picked*>> where;   // clips are made before the edit
    auto& a = App::get();
    std::set<int> shown;
    for (const Part& p : m_engraver.score().parts) shown.insert(p.track);
    for (const Picked& n : notes) {
        const int at = tick + n.tick - first, track = shown.count(n.track) ? n.track : a.selectedTrack();
        const int clip = at < m_engraver.score().bars * m_engraver.score().barTicks() ? clipFor(track, at) : 0;
        if (clip) where.push_back({ clip, &n }); else ++left;
    }
    std::set<Source> added;
    edit(QStringLiteral("Paste notes"), [&](Project& p) {
        for (const auto& [clip, n] : where) {
            const Clip* c = p.clip(clip);
            Pattern* pat = c ? p.pattern(c->patternId) : nullptr;
            if (!pat) continue;
            const int period = std::max(TICKS_PER_STEP, pat->length), at = m_engraver.score().start + tick + n->tick - first;
            Note copy = n->note;
            copy.start = (((at - c->start + c->offset) % period) + period) % period;
            pat->notes.push_back(copy);
            added.insert({ clip, int(pat->notes.size()) - 1 });
        }
        return !where.empty();
    });
    select(added);
    if (left) emit a.statusMessage(QStringLiteral("No room for %1 notes: make the section longer.").arg(left));
}

// ---------------------------------------------------------------------------
// Mouse
// ---------------------------------------------------------------------------
void ScoreView::canvasPress(QMouseEvent* e) {
    m_pressPos = m_mousePos = e->position();
    int page;
    const QPointF at = onPage(e->position(), &page);
    const auto* head = m_engraver.headAt(page, at);
    const auto place = m_engraver.placeAt(page, at);
    m_changed = false;
    if (e->button() == Qt::RightButton) {
        m_drag = Drag::Erase;
        if (head) { m_selection = { head->head.source }; removeSelected(QStringLiteral("Delete note")); }
        return;
    }
    if (e->button() != Qt::LeftButton) return;
    if (e->modifiers() & Qt::ControlModifier && !head) {        // play from here
        if (place.valid) App::get().engine().setPosition(m_engraver.score().start + snapped(place));
        return;
    }
    if (head) {
        const Source s = head->head.source;
        auto chosen = m_selection;
        if (e->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier)) { if (!chosen.erase(s)) chosen.insert(s); }
        else if (!chosen.count(s)) chosen = { s };
        select(chosen);
        m_caret = head->tick;
        if (m_all) { const auto keep = m_selection; App::get().selectTrack(head->head.track); select(keep); }
        hear(head->head.track, head->head.key);
        m_drag = Drag::Notes;
        m_pressed = place;
        m_lastLines = m_lastTicks = 0;
        m_originals = picked();
        return;
    }
    const bool staff = place.valid && place.line >= -11 && place.line <= 19;
    if ((e->modifiers() & Qt::ShiftModifier) || !staff) {
        m_drag = Drag::Box;
        m_boxBase = e->modifiers() & Qt::ShiftModifier ? m_selection : std::set<Source> {};
        select(m_boxBase);
        return;
    }
    // A note where there is none
    const int tick = snapped(place), track = m_engraver.score().parts[size_t(place.part)].track;
    int key;
    { auto g = App::get().project().lock(); key = keyFor(place); }
    m_caret = tick;
    if (m_all) App::get().selectTrack(track);
    if (writeNote(track, place.part, place.staff, tick, key, e->modifiers() & Qt::AltModifier, QStringLiteral("Write a note")) && m_accidental) { m_accidental = 0; emit toolsChanged(); }
}

void ScoreView::canvasMove(QMouseEvent* e) {
    m_mousePos = e->position();
    int page;
    const QPointF at = onPage(e->position(), &page);
    if (m_drag == Drag::None) {
        const auto place = m_engraver.placeAt(page, at);
        const bool head = m_engraver.headAt(page, at);
        const bool show = place.valid && !head && place.line >= -11 && place.line <= 19 && !(e->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier));
        setCursor(cursors::of(head ? cursors::Kind::Grab : show ? cursors::Kind::Pencil : cursors::Kind::Arrow));
        const auto before = m_hover;
        m_hover = show ? place : Engraver::Place {};
        if (show) m_hover.tick = snapped(place);
        if (before.valid != m_hover.valid || before.line != m_hover.line || before.tick != m_hover.tick || before.system != m_hover.system || before.staff != m_hover.staff) update();
        return;
    }
    if (m_drag == Drag::Erase) {
        if (const auto* h = m_engraver.headAt(page, at)) { m_selection = { h->head.source }; removeSelected(QStringLiteral("Delete note")); }
        return;
    }
    if (m_drag == Drag::Box) {
        std::set<Source> s = m_boxBase;
        int from;
        const QPointF a = onPage(m_pressPos, &from);
        const QPointF b = (e->position() - pageCorner(from)) / space();
        for (const auto* h : m_engraver.headsIn(from, QRectF(a, b).normalized())) s.insert(h->head.source);
        select(s);
        update();
        return;
    }
    // Notes: up and down by lines, sideways by the grid once the mouse has really gone that way
    const int lines = int(std::lround((m_pressPos.y() - e->position().y()) / space() * 2));
    const auto place = m_engraver.placeAt(page, at);
    int ticks = 0;
    if (std::abs(e->position().x() - m_pressPos.x()) > 1.4 * space() && place.valid && m_pressed.valid) {
        const int g = std::max(grid(), kSmallest[m_smallest]);
        ticks = int(std::lround((place.tick - m_pressed.tick) / g)) * g;
    }
    if (lines == m_lastLines && ticks == m_lastTicks) return;
    m_lastLines = lines;
    m_lastTicks = ticks;
    auto& a = App::get();
    int heardTrack = 0, heardKey = -1;
    {
        auto g = a.project().lock();
        for (const Picked& o : m_originals) {
            const Clip* c = a.project().clip(o.source.clip);
            Pattern* pat = c ? a.project().pattern(c->patternId) : nullptr;
            if (!pat || o.source.index >= int(pat->notes.size())) continue;
            Note& n = pat->notes[size_t(o.source.index)];
            const int period = std::max(TICKS_PER_STEP, pat->length);
            n.start = std::clamp(o.note.start + ticks, 0, period - 1);
            const Track* t = a.project().track(o.track);
            if (t && isPercussion(*t)) {
                if (pads::is(*t)) for (size_t i = 0; i < m_engraver.score().parts.size(); ++i) if (m_engraver.score().parts[i].track == o.track && lines) n.key = keyAt(int(i), 0, o.line + lines, 0);
                if (!lines) n.key = o.note.key;
            } else if (!lines) {
                n.key = o.note.key;
            } else {
                // The next line of the key: a sharp that was written does not follow
                const Part& part = partOf(o.track);
                const Spelling s = spell(o.note.key + c->transpose + part.written, part.fifths);
                n.key = std::clamp(soundOf(s.diatonic + lines, alterOf(s.diatonic + lines, part.fifths)) - part.written - c->transpose, 0, 127);
            }
            if (heardKey < 0) { heardTrack = o.track; heardKey = n.key + c->transpose; }
        }
    }
    m_changed = true;
    emit a.notesChanged(0);
    if (heardKey >= 0) hear(heardTrack, heardKey);
}

void ScoreView::canvasRelease(QMouseEvent*) {
    if (m_drag == Drag::Notes && m_changed) App::get().commit(QStringLiteral("Move notes"));
    m_drag = Drag::None;
    m_changed = false;
    update();
}
void ScoreView::canvasHoverLeave() { if (m_hover.valid) { m_hover = {}; update(); } }

QString ScoreView::canvasHint(const QPointF& pos, QRectF* part) const {
    int page;
    const QPointF at = onPage(pos, &page);
    if (const auto* h = m_engraver.headAt(page, at)) {
        *part = QRectF(contentOf(page, h->box.topLeft()), h->box.size() * space());
        return QStringLiteral("%1\nDrag it up, down or sideways. Shift+click: select several. Right-click: delete. Choose a length above to change it").arg(noteName(h->head.key));
    }
    return {};
}

// ---------------------------------------------------------------------------
// Keyboard
// ---------------------------------------------------------------------------
int ScoreView::currentPart() const {
    const auto& parts = m_engraver.score().parts;
    if (m_all) for (size_t i = 0; i < parts.size(); ++i) if (parts[i].track == App::get().selectedTrack()) return int(i);
    return 0;
}

void ScoreView::enter(int part, int key, bool chord, float velocity) {
    const int end = m_engraver.score().bars * m_engraver.score().barTicks(), tick = chord ? std::max(0, m_caret - valueTicks()) : m_caret;
    if (tick >= end) { emit App::get().statusMessage(QStringLiteral("The end of the score: make the section longer to go on.")); return; }
    const Part& p = m_engraver.score().parts[size_t(part)];
    const int next = std::min(tick + valueTicks(), end);
    writeNote(p.track, part, p.staves.size() == 2 && key < 60 ? 1 : 0, tick, key, false, QStringLiteral("Write a note"), velocity);
    m_caret = next;
    if (m_accidental) { m_accidental = 0; emit toolsChanged(); }
    showCaret();
}

bool ScoreView::typeLetter(QKeyEvent* e) {
    const Score& s = m_engraver.score();
    const int letter = int(QStringLiteral("CDEFGAB").indexOf(QChar(e->key())));
    if (s.parts.empty() || letter < 0) return false;
    // The nearest one to the note before
    const int part = currentPart();
    const int fifths = s.parts[size_t(part)].fifths, written = s.parts[size_t(part)].written;
    const Spelling last = spell(m_lastKey + written, fifths);
    int diatonic = last.diatonic - (((last.diatonic - letter) % 7) + 7) % 7;
    if (last.diatonic - diatonic > 3) diatonic += 7;
    const int alter = m_accidental == 1 ? 1 : m_accidental == 2 ? -1 : m_accidental == 3 ? 0 : alterOf(diatonic, fifths);
    int key = std::clamp(soundOf(diatonic, alter) - written, 0, 127);
    if (s.parts[size_t(part)].staves[0].clef == Clef::Percussion) { auto g = App::get().project().lock(); key = keyAt(part, 0, letter + 1, 0); }
    enter(part, key, e->modifiers() & Qt::ShiftModifier, 0.8f);
    return true;
}

// Keys pressed together are a chord
void ScoreView::played(int track, int key, float velocity) {
    if (!m_keyboard || !isVisible() || App::get().engine().isPlaying() || m_engraver.score().parts.empty()) return;
    const int part = currentPart();
    if (m_engraver.score().parts[size_t(part)].track != track) return;
    const bool chord = m_playedAt.isValid() && m_playedAt.elapsed() < 90;
    m_playedAt.start();
    enter(part, key, chord, velocity);
}

void ScoreView::showCaret() {
    const auto spot = m_engraver.spotOf(m_caret);
    if (spot.page >= 0) {
        const QRectF r(contentOf(spot.page, { spot.x, spot.top }), QSizeF(1, (spot.bottom - spot.top) * space()));
        if (r.top() < scrollY || r.bottom() > scrollY + height()) setScrollY(r.center().y() - height() / 2);
    }
    update();
}

void ScoreView::keyPressEvent(QKeyEvent* e) {
    const bool ctrl = e->modifiers() & Qt::ControlModifier, alt = e->modifiers() & (Qt::AltModifier | Qt::MetaModifier);
    static std::vector<Picked> clipboard;
    e->accept();
    if (ctrl && !alt) {
        switch (e->key()) {
        case Qt::Key_A: {
            std::set<Source> all;
            for (int i = 0; i < m_engraver.pages(); ++i) for (const auto* h : m_engraver.headsIn(i, kAnywhere)) all.insert(h->head.source);
            select(all);
            return;
        }
        case Qt::Key_C: clipboard = picked(); return;
        case Qt::Key_X: clipboard = picked(); if (!clipboard.empty()) removeSelected(QStringLiteral("Cut notes")); return;
        case Qt::Key_V: paste(clipboard, m_caret); return;
        case Qt::Key_D: {
            const auto notes = picked();
            int first = INT_MAX, end = 0;
            for (const Picked& n : notes) { first = std::min(first, n.tick); end = std::max(end, n.tick + n.note.length); }
            if (!notes.empty()) paste(notes, first + std::max(PPQ, (end - first + PPQ - 1) / PPQ * PPQ));
            return;
        }
        case Qt::Key_Up: moveSelected(12); return;
        case Qt::Key_Down: moveSelected(-12); return;
        default: break;
        }
        CanvasItem::keyPressEvent(e);
        return;
    }
    if (alt) { CanvasItem::keyPressEvent(e); return; }
    if (m_keyboard && e->key() >= Qt::Key_A && e->key() <= Qt::Key_G && typeLetter(e)) return;
    const int bars = m_engraver.score().bars * m_engraver.score().barTicks();
    switch (e->key()) {
    case Qt::Key_Return:
    case Qt::Key_Enter: setKeyboard(!m_keyboard); return;
    case Qt::Key_Delete: if (!m_selection.empty()) removeSelected(QStringLiteral("Delete notes")); return;
    case Qt::Key_Backspace:
        if (!m_selection.empty()) { removeSelected(QStringLiteral("Delete notes")); return; }
        if (m_keyboard) {       // the last thing that was written
            std::set<Source> last;
            int at = -1;
            for (int i = 0; i < m_engraver.pages(); ++i)
                for (const auto* h : m_engraver.headsIn(i, kAnywhere)) {
                    if (h->tick >= m_caret || h->head.tieIn || (m_all && h->head.track != App::get().selectedTrack())) continue;
                    if (h->tick > at) { at = h->tick; last.clear(); }
                    if (h->tick == at) last.insert(h->head.source);
                }
            if (at >= 0) { m_selection = last; removeSelected(QStringLiteral("Delete notes")); m_caret = at; showCaret(); }
        }
        return;
    case Qt::Key_Escape: if (m_selection.empty()) setKeyboard(false); else select({}); return;
    case Qt::Key_Up: if (!m_selection.empty()) { moveSelected(1); return; } break;
    case Qt::Key_Down: if (!m_selection.empty()) { moveSelected(-1); return; } break;
    case Qt::Key_Left:
    case Qt::Key_Right:
        m_caret = std::clamp(m_caret + (e->key() == Qt::Key_Right ? 1 : -1) * valueTicks(), 0, bars);
        showCaret();
        return;
    case Qt::Key_S: if (!m_selection.empty()) { slur(); return; } break;
    default: break;
    }
    if (m_keyboard) {       // else letters and digits play the instrument, as everywhere
        switch (e->key()) {
        case Qt::Key_1: setDuration(1); return;
        case Qt::Key_2: setDuration(2); return;
        case Qt::Key_3: setDuration(4); return;
        case Qt::Key_4: setDuration(8); return;
        case Qt::Key_5: setDuration(16); return;
        case Qt::Key_6: setDuration(32); return;
        case Qt::Key_Period: setDotted(!m_dotted); return;
        case Qt::Key_T: setTriplet(!m_triplet); return;
        case Qt::Key_R:
        case Qt::Key_0: m_caret = std::min(bars, m_caret + valueTicks()); showCaret(); return;     // a rest
        case Qt::Key_Plus: setAccidental(1); return;
        case Qt::Key_Minus: setAccidental(2); return;
        case Qt::Key_Equal: setAccidental(3); return;
        default: return;    // nothing else is written by mistake
        }
    }
    CanvasItem::keyPressEvent(e);
}

// ---------------------------------------------------------------------------
// Painting
// ---------------------------------------------------------------------------
void ScoreView::paintCanvas(QPainter& p, const QRect& vis) {
    const auto& t = Theme::c();
    crisp::fill(p, vis, t.dark ? QColor(0x1b, 0x1b, 0x1e) : QColor(0xc9, 0xca, 0xce));
    const Engraver::Ink ink;
    const QSizeF sheet(Engraver::SHEET_W * m_px, Engraver::SHEET_H * m_px);
    for (int page = 0; page < m_engraver.pages(); ++page) {
        const QRectF r(pageCorner(page), sheet);
        if (!r.adjusted(-8, -8, 8, 8).intersects(vis)) continue;
        for (int i = 3; i > 0; --i) crisp::fill(p, r.adjusted(-i, -i + 2, i, i + 2), QColor(0, 0, 0, 22));
        crisp::fill(p, r, QColor(0xfd, 0xfb, 0xf5));        // paper is never quite white
        p.save();
        p.setClipRect(r);
        p.translate(r.topLeft());
        p.scale(space(), space());
        m_engraver.paint(p, page, m_selection, m_played, ink);
        // The note that a click would write
        if (m_hover.valid && m_drag == Drag::None && m_engraver.pageOf(m_hover.system) == page) {
            const QPointF at = m_engraver.pointOf(m_hover);
            const double top = m_engraver.staffTop(m_hover.system, m_hover.part, m_hover.staff);
            QColor ghost = ink.selected;
            ghost.setAlpha(120);
            p.setPen(QPen(ghost, 0.16));
            for (int l = -2; l >= m_hover.line; l -= 2) p.drawLine(QPointF(at.x() - 1, top + 4 - l * 0.5), QPointF(at.x() + 1, top + 4 - l * 0.5));
            for (int l = 10; l <= m_hover.line; l += 2) p.drawLine(QPointF(at.x() - 1, top + 4 - l * 0.5), QPointF(at.x() + 1, top + 4 - l * 0.5));
            p.translate(at.x() - 0.59, at.y());
            p.fillPath(MusicFont::get().path(m_duration == 1 ? glyph::WholeHead : m_duration == 2 ? glyph::HalfHead : glyph::BlackHead), ghost);
            if (m_accidental) { p.translate(-1.25, 0); p.fillPath(MusicFont::get().path(m_accidental == 1 ? glyph::Sharp : m_accidental == 2 ? glyph::Flat : glyph::Natural), ghost); }
        }
        p.restore();
        // Where the keyboard writes
        if (m_keyboard)
            if (const auto spot = m_engraver.spotOf(std::min(m_caret, m_engraver.score().bars * m_engraver.score().barTicks() - 1)); spot.page == page) {
                QColor c = ink.selected;
                c.setAlpha(150);
                const QPointF top = contentOf(page, { spot.x, spot.top + 0.5 });
                crisp::fill(p, QRectF(top.x() - 1, top.y(), 2, (spot.bottom - spot.top - 1) * space()), c);
            }
    }
    if (m_drag == Drag::Box) {
        const QRectF box = QRectF(m_pressPos, m_mousePos).normalized();
        QColor c = t.accent;
        p.setPen(QPen(c, 1));
        c.setAlpha(35);
        p.setBrush(c);
        p.drawRect(box);
    }
}

void ScoreView::follow() {
    auto& a = App::get();
    QRectF cursor;
    int played = -1;
    if (a.engine().isPlaying()) {
        const double tick = a.engine().shownTicks() - m_engraver.score().start;
        const auto spot = tick >= 0 ? m_engraver.spotOf(tick) : Engraver::Spot {};
        if (spot.page >= 0) {
            const QPointF top = contentOf(spot.page, { spot.x, spot.top });
            const double h = (spot.bottom - spot.top) * space();
            // Turn the page: the line being played stays in sight
            if (m_cursor.isEmpty() || std::abs(top.y() - scrollY - m_cursor.y()) > 1)
                if (top.y() < scrollY || top.y() + h > scrollY + height()) setScrollY(top.y() - 40);
            cursor = QRectF(top.x() - scrollX, top.y() - scrollY, 2, h);
            played = int(tick);
        }
    }
    // The notes that sound are coloured: painted again only when they change
    std::set<Source> sounding;
    if (played >= 0)
        if (const auto spot = m_engraver.spotOf(played); spot.page >= 0)
            for (const auto* h : m_engraver.headsIn(spot.page, QRectF(0, spot.top - 6, m_engraver.pageWidth(), spot.bottom - spot.top + 12)))
                if (played >= h->tick && played < h->tick + h->length) sounding.insert({ h->head.source.clip, h->head.source.index * 4096 + h->tick / TICKS_PER_STEP });
    m_played = played;
    if (sounding != m_sounding) { m_sounding = sounding; update(); }
    if (cursor != m_cursor) { m_cursor = cursor; emit cursorMoved(); }
}

// ---------------------------------------------------------------------------
// Files
// ---------------------------------------------------------------------------
bool ScoreView::exportPdf(const QString& path, QString* error) {
    Engraver paper;
    { auto g = App::get().project().lock(); paper.lay(readScore(true), heading(), m_names); }
    QPdfWriter pdf(path);
    pdf.setPageSize(QPageSize(QPageSize::A4));
    pdf.setPageMargins(QMarginsF(0, 0, 0, 0));
    pdf.setResolution(600);
    pdf.setTitle(App::get().project().title);
    pdf.setCreator(QStringLiteral("Halfstar Studio"));
    QPainter p;
    if (!p.begin(&pdf)) { if (error) *error = QStringLiteral("This file cannot be written."); return false; }
    const Engraver::Ink black { Qt::black, Qt::black, Qt::black, Qt::white };
    for (int i = 0; i < paper.pages(); ++i) {
        if (i) pdf.newPage();
        p.save();
        p.scale(pdf.width() / paper.pageWidth(), pdf.width() / paper.pageWidth());
        paper.paint(p, i, {}, -1, black);
        p.restore();
    }
    return p.end();
}

bool ScoreView::exportXml(const QString& path, QString* error) {
    Score s;
    Heading h;
    { auto g = App::get().project().lock(); s = readScore(true); h = heading(); }
    return writeXml(path, s, h.title, h.composer, error);
}

void ScoreView::show(bool chords, bool sections, Engraver::Names names) {
    m_chords = chords;
    m_sections = sections;
    m_names = names;
    QSettings q;
    q.setValue("score/chords", chords);
    q.setValue("score/sections", sections);
    q.setValue("score/names", int(names));
    rebuild();
}

void ScoreView::setWords(bool on) {
    m_words = on;
    QSettings().setValue("score/words", on);
    rebuild();
}

void ScoreView::showViewMenu() {
    QMenu m;
    const auto add = [&](const QString& text, bool on, const std::function<void()>& fn) {
        QAction* a = m.addAction(text, this, fn);
        a->setCheckable(true);
        a->setChecked(on);
    };
    add(QStringLiteral("Names of the chords"), m_chords, [this] { show(!m_chords, m_sections, m_names); });
    add(QStringLiteral("Sections of the song"), m_sections, [this] { show(m_chords, !m_sections, m_names); });
    add(QStringLiteral("Lyrics, when their lines are timed"), m_words, [this] { setWords(!m_words); });
    // The part of a clarinet or a saxophone, in its own key
    int now = 0;
    bool melodic = false;
    { auto g = App::get().project().lock(); if (const Track* t = App::get().project().track(App::get().selectedTrack()); t && t->isInstrument()) { now = t->written; melodic = !isPercussion(*t); } }
    QMenu* written = m.addMenu(QStringLiteral("Written for"));
    written->setEnabled(melodic);
    for (const Reader& r : readers()) {
        QAction* a = written->addAction(QString::fromUtf8(r.name), this, [this, r] { setWritten(r.written); });
        a->setCheckable(true);
        a->setChecked(now == r.written);
    }
    m.addSection(QStringLiteral("In the notes"));
    const auto names = [&](const QString& text, Engraver::Names n) { add(text, m_names == n, [this, n] { show(m_chords, m_sections, n); }); };
    names(QStringLiteral("Nothing"), Engraver::Names::None);
    names(QStringLiteral("C D E F G A B"), Engraver::Names::Letters);
    names(QStringLiteral("Do Ré Mi Fa Sol La Si"), Engraver::Names::Syllables);
    m.exec(QCursor::pos());
}

void ScoreView::showFileMenu() {
    QMenu m;
    const auto save = [this](const QString& title, const QString& extension, const QString& filter, const std::function<bool(const QString&, QString*)>& write) {
        QString path = QFileDialog::getSaveFileName(nullptr, title, App::get().project().title + QLatin1Char('.') + extension, filter);
        if (path.isEmpty()) return;
        QString error;
        if (!write(path, &error)) QMessageBox::warning(nullptr, title, error);
        else emit App::get().statusMessage(QStringLiteral("Saved to %1").arg(QDir::toNativeSeparators(path)));
    };
    m.addAction(QStringLiteral("Save the score as PDF…"), [this, save] { save(QStringLiteral("Save as PDF"), QStringLiteral("pdf"), QStringLiteral("PDF (*.pdf)"), [this](const QString& f, QString* e) { return exportPdf(f, e); }); })->setEnabled(hasInstrument());
    m.addAction(QStringLiteral("Save as MusicXML, for other score editors…"), [this, save] { save(QStringLiteral("Save as MusicXML"), QStringLiteral("musicxml"), QStringLiteral("MusicXML (*.musicxml)"), [this](const QString& f, QString* e) { return exportXml(f, e); }); })->setEnabled(hasInstrument());
    m.addSeparator();
    m.addAction(QStringLiteral("Open a MusicXML score as tracks…"), [] { importScore(); });
    m.exec(QCursor::pos());
}

// ---------------------------------------------------------------------------
MusicSign::MusicSign(QQuickItem* parent) : CrispItem(parent) {
    setAntialiasing(true);
    connect(this, &MusicSign::changed, this, [this] { update(); });
}
void MusicSign::paint(QPainter* p) {
    // The font has no bows and no hairpins: 1 a slur, 2 louder, 3 softer
    QPainterPath drawn;
    if (m_code == 1) { drawn.moveTo(-1.4, 0.4); drawn.cubicTo(-0.7, -0.75, 0.7, -0.75, 1.4, 0.4); drawn.cubicTo(0.7, -0.45, -0.7, -0.45, -1.4, 0.4); }
    if (m_code == 2 || m_code == 3) {
        const double tip = m_code == 2 ? -1.3 : 1.3;
        QPainterPath lines(QPointF(-tip, -0.55));
        lines.lineTo(tip, 0);
        lines.lineTo(-tip, 0.55);
        QPainterPathStroker pen;
        pen.setWidth(0.17);
        drawn = pen.createStroke(lines);
    }
    const QPainterPath& path = drawn.isEmpty() ? MusicFont::get().path(char32_t(m_code)) : drawn;
    const QRectF box = path.boundingRect();
    p->translate(width() / 2, height() / 2);
    p->scale(m_size, m_size);
    p->translate(-box.center());
    p->fillPath(path, m_color);
}

} // namespace halfstar::score
