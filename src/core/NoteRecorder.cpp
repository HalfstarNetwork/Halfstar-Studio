#include "NoteRecorder.h"
#include "App.h"
#include "ClipEditing.h"

#include <QSettings>
#include <algorithm>
#include <cmath>

namespace halfstar {

NoteRecorder::Timing NoteRecorder::timing() {
    const QSettings s;
    Timing t;
    t.grid = std::clamp(s.value("recording/noteGrid", t.grid).toInt(), 0, TICKS_PER_BAR);
    t.halfway = s.value("recording/noteHalfway", false).toBool();
    return t;
}

void NoteRecorder::setTiming(const Timing& t) {
    QSettings s;
    s.setValue("recording/noteGrid", t.grid);
    s.setValue("recording/noteHalfway", t.halfway);
}

int NoteRecorder::Timing::start(double tick) const {
    if (grid <= 0) return int(std::lround(tick));
    const double to = std::round(tick / grid) * grid;
    return int(std::lround(halfway ? (tick + to) / 2 : to));
}

// The clip that takes a note: the one that is there, the one that was begun and goes on, or a new one
// between its neighbours
Clip* NoteRecorder::clipFor(Project& p, int track, int tick) {
    if (Clip* c = p.noteClipAt(track, tick)) return c;
    const Track* t = p.track(track);
    if (!t || !t->isInstrument()) return nullptr;
    const int bar = p.meter.barTicks();
    int from = tick / bar * bar, to = from + bar;
    if (p.looping && tick >= p.loopStart && tick < p.loopEnd) { from = p.loopStart; to = std::max(p.loopEnd, from + bar); }
    for (const Clip& c : p.clips) {
        if (c.track != track || c.type != ClipType::Notes) continue;
        if (c.start > tick) to = std::min(to, c.start);
        else from = std::max(from, c.start + c.length);
    }
    if (to <= from) return nullptr;
    // Played on and on: the same clip gets longer
    if (const auto own = m_own.find(track); own != m_own.end())
        if (Clip* c = p.clip(own->second); c && c->start + c->length == from)
            if (Pattern* pat = p.pattern(c->patternId); pat && pat->length == c->length && c->offset == 0) {
                c->length = to - c->start;
                pat->length = c->length;
                return c;
            }
    Clip& c = p.addNoteClip(track, from, to - from, to - from);
    m_own[track] = c.id;
    return &c;
}

void NoteRecorder::put(Project& p, Clip& c, const Played& n, int start) {
    Pattern* pat = p.pattern(c.patternId);
    if (!pat) return;
    const int period = std::max(TICKS_PER_STEP, pat->length);
    Note made;
    made.start = ((start - c.start + c.offset) % period + period) % period;
    made.length = std::clamp(int(std::lround(n.end - n.start)), TICKS_PER_STEP / 4, period);
    made.key = std::clamp(n.key - c.transpose, 0, 127);
    made.velocity = std::clamp(n.velocity, 0.05f, 1.f);
    for (Note& o : pat->notes) {
        if (o.key != made.key) continue;
        // The same one, played again on another pass: only once, or it would sound louder
        if (o.start == made.start) { o.velocity = made.velocity; o.length = std::max(o.length, made.length); return; }
        if (o.start < made.start && o.start + o.length > made.start) o.length = made.start - o.start;
        else if (o.start > made.start && made.start + made.length > o.start) made.length = o.start - made.start;
    }
    pat->notes.push_back(made);
}

int NoteRecorder::write(Project& p, const std::vector<Played>& notes, const Timing& t) {
    int count = 0;
    for (const Played& n : notes) {
        int start = std::max(0, t.start(n.start));
        // A little early on the first beat of the loop: it is the first beat
        if (p.looping && n.start >= p.loopStart && n.start < p.loopEnd && start >= p.loopEnd) start = p.loopStart;
        Clip* c = clipFor(p, n.track, start);
        if (!c) continue;
        put(p, *c, n, start);
        ++count;
    }
    return count;
}

int NoteRecorder::punch(Project& p, const std::vector<Played>& notes, const Timing& t) {
    const int from = p.loopStart, to = std::max(p.loopStart + 1, p.loopEnd);
    int count = 0;
    for (Played n : notes) {
        const int start = t.start(n.start);
        if (start < from || start >= to) continue;
        const Track* track = p.track(n.track);
        if (!track || !track->isInstrument()) continue;
        if (m_cleared.insert(n.track).second) {
            std::vector<int> there;
            for (const Clip& c : p.clips) if (c.track == n.track && c.type == ClipType::Notes && c.start < to && c.start + c.length > from) there.push_back(c.id);
            clips::Ids gone;
            for (int id : there) {
                if (p.clip(id)->start < from) id = clips::split(p, id, from);
                if (const Clip* c = p.clip(id); c && c->start + c->length > to) clips::split(p, id, to);
                if (id) gone.insert(id);
            }
            clips::remove(p, gone);
            m_own[n.track] = p.addNoteClip(n.track, from, to - from, std::max(TICKS_PER_STEP, to - from)).id;
        }
        n.end = std::min(n.end, n.start + (to - start));
        if (Clip* c = p.clip(m_own[n.track])) { put(p, *c, n, start); ++count; }
    }
    return count;
}

void NoteRecorder::follow() {
    auto& a = App::get();
    auto& e = a.engine();
    const bool playing = e.isPlaying();
    if (playing && !m_running) { begin(); m_waiting.clear(); m_pass = 0; }
    const bool ended = m_running && !playing;
    m_running = playing;
    if (playing) m_punching = e.isPunching();
    const auto finish = [&] { if (std::exchange(m_changed, false)) a.commit(QStringLiteral("Record notes")); };

    const Timing t = timing();
    int pass = m_pass;
    for (const auto& n : e.takePlayed(ended)) {
        m_waiting.push_back({ n.track, n.key, n.velocity, n.start, n.end });
        pass = std::max(pass, n.pass);
    }
    if (m_waiting.empty()) { if (ended) finish(); return; }
    // Each time the loop starts again is a step of its own: Undo takes the last pass back
    if (pass > m_pass) { finish(); m_pass = pass; }
    const double now = e.positionTicks();
    std::vector<Played> ready;
    std::erase_if(m_waiting, [&](const Played& n) {
        const bool passed = ended || t.start(n.start) <= now || now < n.start;
        if (passed) ready.push_back(n);
        return passed;
    });
    if (ready.empty()) return;
    int count;
    {
        auto g = a.project().lock();
        count = m_punching ? punch(a.project(), ready, t) : write(a.project(), ready, t);
    }
    if (count) {
        m_changed = true;
        a.notifyChanged(false);
        emit a.notesChanged(0);
    }
    if (ended) finish();
}

} // namespace halfstar
