// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#include "ChordBoard.h"
#include "Fitting.h"
#include "Transcriber.h"
#include "audio/Sample.h"
#include "core/Warp.h"
#include "core/App.h"
#include "core/Arranging.h"
#include "core/NoteEdits.h"
#include "core/Pads.h"
#include "core/Section.h"
#include "ui/widgets/Meter.h"

#include <QSettings>
#include <QGuiApplication>
#include <algorithm>
#include <map>

namespace halfstar {

using namespace harmony;

ChordBoard::ChordBoard(QObject* parent) : QObject(parent) {
    QSettings s;
    m_voicing = std::clamp(s.value(QStringLiteral("chords/voicing"), 0).toInt(), 0, int(Voicing::Count) - 1);
    m_rhythm = std::clamp(s.value(QStringLiteral("chords/rhythm"), 0).toInt(), 0, rhythmCount() - 1);
    m_octave = std::clamp(s.value(QStringLiteral("chords/octave"), 0).toInt(), -2, 2);
    m_bass = s.value(QStringLiteral("chords/bass"), true).toBool();
    auto& a = App::get();
    connect(&a, &App::projectChanged, this, &ChordBoard::reload);
    connect(&a, &App::notesChanged, this, &ChordBoard::reload);
    connect(&a, &App::trackSelected, this, &ChordBoard::reload);
    connect(&a, &App::historyChanged, this, &ChordBoard::reload);
    connect(&a, &App::projectReplaced, this, [this] { m_halves.clear(); m_selected = 0; silence(); reload(); });
    connect(&UiClock::instance(), &UiClock::tick, this, &ChordBoard::follow);
    m_release.setSingleShot(true);
    connect(&m_release, &QTimer::timeout, this, &ChordBoard::silence);
    reload();
}

// ---------------------------------------------------------------------------
// Reading
// ---------------------------------------------------------------------------
void ChordBoard::reload() {
    auto& a = App::get();
    std::vector<Slot> slots_;
    {
        auto g = a.project().lock();
        const Project& p = a.project();
        const Track* t = p.track(a.selectedTrack());
        const bool plays = t && t->isInstrument() && !pads::is(*t) && arranging::drumRole(*t).isEmpty();
        m_track = plays ? t->id : 0;
        m_name = plays ? t->name : QString();
        m_root = p.scaleRoot;
        m_scale = p.scale;
        m_barTicks = p.meter.barTicks();
        m_bars = std::max(1, section::length(p) / m_barTicks);
        if (plays) {
            std::vector<Note> notes;
            const int end = p.loopStart + m_bars * m_barTicks;
            for (Note n : arranging::songNotes(p, t->id)) {
                if (n.start + n.length <= p.loopStart || n.start >= end) continue;
                n.length = std::min(n.start + n.length, end) - std::max(n.start, p.loopStart);
                n.start = std::max(n.start, p.loopStart) - p.loopStart;
                notes.push_back(n);
            }
            const auto spans = noteedits::harmony(notes, m_bars, m_barTicks);
            // The chord that is heard the longest in a part of a bar
            const auto main = [&](int from, int to) {
                std::map<QString, int> heard;
                for (const auto& c : spans) if (const int n = std::min(to, c.end) - std::max(from, c.start); n > 0) heard[c.name] += n;
                QString best;
                int most = 0;
                for (const auto& [name, n] : heard) if (n > most) { most = n; best = name; }
                return best;
            };
            const auto slot = [&](int from, int to, const QString& name) {
                Slot s { from, to - from, false, name, {}, false };
                int lowest = 127;
                for (const Note& n : notes) if (!n.mute && n.start < to && n.start + n.length > from) { s.filled = true; lowest = std::min(lowest, n.key); }
                s.known = parse(name, &s.chord);
                // "C/G" has a low G. When all is played by the right hand, it is only C with its notes in another order
                if (!m_bass || lowest >= 48) s.chord.bass = -1;
                return s;
            };
            for (int bar = 0; bar < m_bars; ++bar) {
                const int from = bar * m_barTicks, middle = from + m_barTicks / 2, to = from + m_barTicks;
                const QString first = main(from, middle), second = main(middle, to);
                const bool two = m_halves.count(p.loopStart + from) || (!first.isEmpty() && !second.isEmpty() && first != second);
                if (two) { slots_.push_back(slot(from, middle, first)); slots_.push_back(slot(middle, to, second)); }
                else slots_.push_back(slot(from, to, main(from, to)));
            }
        }
    }
    m_slots = std::move(slots_);
    m_selected = std::clamp(m_selected, 0, std::max(0, int(m_slots.size()) - 1));
    emit changed();
    emit selectionChanged();
    follow();
}

void ChordBoard::follow() {
    int now = -1;
    if (auto& e = App::get().engine(); e.isPlaying() && !m_slots.empty()) {
        int start;
        { auto g = App::get().project().lock(); start = App::get().project().loopStart; }
        const double at = e.positionTicks() - start;
        for (int i = 0; i < int(m_slots.size()); ++i) if (at >= m_slots[size_t(i)].start && at < m_slots[size_t(i)].start + m_slots[size_t(i)].length) now = i;
    }
    if (now != m_playing) { m_playing = now; emit playingChanged(); }
}

QVariantList ChordBoard::slotList() const {
    QVariantList out;
    const bool flats = writtenWithFlats(m_root, m_scale);
    const auto own = harmony::options(m_root, m_scale, Kind::Triad, nullptr);
    for (const Slot& s : m_slots) {
        bool inKey = false;
        const QString degree = s.known ? degreeOf(s.chord, m_root, m_scale) : QString();
        if (s.known) for (const Option& o : own) if (o.inKey && o.chord.root == s.chord.root) {
            const auto a = o.chord.steps(), b = s.chord.steps();        // the same third
            inKey = b.size() > 1 && (a[1] == b[1] || (b[1] != 3 && b[1] != 4));
        }
        out << QVariantMap { { "start", s.start }, { "length", s.length }, { "bar", s.start / m_barTicks }, { "name", s.known ? s.chord.name(flats || (!inKey && degree.startsWith(QLatin1Char('b')))) : s.name },
                             { "degree", degree }, { "inKey", inKey }, { "other", s.filled && !s.known } };
    }
    return out;
}

QVariantList ChordBoard::options() const {
    QVariantList out;
    const bool flats = writtenWithFlats(m_root, m_scale);
    const Slot* now = m_selected < int(m_slots.size()) ? &m_slots[size_t(m_selected)] : nullptr;
    // The one before, or the last: the section is a loop
    const Slot* before = m_slots.size() < 2 || !now ? nullptr : m_selected > 0 ? &m_slots[size_t(m_selected) - 1] : &m_slots.back();
    const auto all = harmony::options(m_root, m_scale, Kind(m_kind), before && before->known ? &before->chord : nullptr);
    for (int i = 0; i < int(all.size()); ++i)
        // A chord that is borrowed a semitone lower is written with a flat: Eb in G, not D#
        out << QVariantMap { { "index", i }, { "name", all[size_t(i)].chord.name(flats || all[size_t(i)].degree.startsWith(QLatin1Char('b'))) }, { "degree", all[size_t(i)].degree }, { "inKey", all[size_t(i)].inKey },
                             { "follows", all[size_t(i)].follows }, { "current", now && now->known && now->chord == all[size_t(i)].chord } };
    return out;
}

QStringList ChordBoard::kinds() const { QStringList l; for (int i = 0; i < int(Kind::Count); ++i) l << kindName(Kind(i)); return l; }
QStringList ChordBoard::voicings() const { QStringList l; for (int i = 0; i < int(Voicing::Count); ++i) l << voicingName(Voicing(i)); return l; }
QStringList ChordBoard::rhythms() const { QStringList l; for (int i = 0; i < rhythmCount(); ++i) l << rhythmName(i); return l; }
QStringList ChordBoard::moods() const { QStringList l; for (const auto& p : progressions()) l << p.mood; return l; }
QStringList ChordBoard::rootNames() const { QStringList l; for (int i = 0; i < 12; ++i) l << Chord { i, {}, -1 }.name(); return l; }
QStringList ChordBoard::scaleNames() const { QStringList l; for (int i = 0; i < int(ScaleType::Count); ++i) l << scaleName(ScaleType(i)); return l; }

// ---------------------------------------------------------------------------
// Hearing
// ---------------------------------------------------------------------------
void ChordBoard::sound(const std::vector<int>& keys, int bass) {
    silence();
    auto& e = App::get().engine();
    if (!m_track || e.isPlaying() || keys.empty()) return;      // the song already plays them
    m_soundingTrack = m_track;
    m_sounding = keys;
    if (bass >= 0) m_sounding.push_back(bass);
    for (const int k : m_sounding) e.liveNote(m_track, k, 0.72f, true, true);
    m_release.start(900);
}

void ChordBoard::silence() {
    m_release.stop();
    for (const int k : m_sounding) App::get().engine().liveNote(m_soundingTrack, k, 0, false);
    m_sounding.clear();
}

std::vector<int> ChordBoard::keysOf(int slot) const {
    std::vector<int> keys;
    if (slot < 0 || slot >= int(m_slots.size())) return keys;
    const Slot& s = m_slots[size_t(slot)];
    auto g = App::get().project().lock();
    const Project& p = App::get().project();
    const int from = p.loopStart + s.start, to = from + s.length;
    for (const Note& n : arranging::songNotes(p, m_track)) if (n.start >= from && n.start < to) keys.push_back(n.key);
    std::sort(keys.begin(), keys.end());
    keys.erase(std::unique(keys.begin(), keys.end()), keys.end());
    // The left hand is not a part of the voicing
    if (s.known && keys.size() > 3 && keys[0] == bassKey(s.chord) && keys[1] - keys[0] > 4) keys.erase(keys.begin());
    if (keys.size() > 6) keys.resize(6);
    return keys;
}

void ChordBoard::select(int slot) {
    if (slot < 0 || slot >= int(m_slots.size())) return;
    m_selected = slot;
    emit selectionChanged();
    const Slot& s = m_slots[size_t(slot)];
    sound(keysOf(slot), s.known && m_bass ? bassKey(s.chord) : -1);
}

void ChordBoard::step(int by) { if (!m_slots.empty()) select(std::clamp(m_selected + by, 0, int(m_slots.size()) - 1)); }

void ChordBoard::hear(int option) {
    const Slot* before = m_selected > 0 && m_selected < int(m_slots.size()) ? &m_slots[size_t(m_selected) - 1] : nullptr;
    const auto all = harmony::options(m_root, m_scale, Kind(m_kind), nullptr);
    if (option < 0 || option >= int(all.size())) return;
    const Chord& c = all[size_t(option)].chord;
    sound(voice(c, Voicing(m_voicing), before ? keysOf(m_selected - 1) : std::vector<int>(), centre()), m_bass ? bassKey(c) : -1);
}

// ---------------------------------------------------------------------------
// Writing
// ---------------------------------------------------------------------------
// The project is locked. before: the keys of the chord before, then those of this one
void ChordBoard::writeOne(Project& p, int track, const Slot& s, const Chord* c, std::vector<int>& before) const {
    const int from = p.loopStart + s.start, to = from + s.length;
    const auto keys = c ? voice(*c, Voicing(m_voicing), before, centre()) : std::vector<int>();
    for (int at = from; at < to;) {
        const int id = section::clipAt(p, track, at, c != nullptr);
        const Clip* clip = id ? p.clip(id) : nullptr;
        Pattern* pat = clip ? p.pattern(clip->patternId) : nullptr;
        if (!pat) { at += TICKS_PER_STEP; continue; }
        // Each bar can be changed: the repeats of a short pattern are written out
        section::SectionClip place;
        if (!section::active(p, track, id, &place) || place.clip != id) return;
        if (place.period < place.to - place.from) {
            section::unroll(*pat, place.to - place.from);
            if (!section::active(p, track, id, &place)) return;
        }
        const int end = std::min(to, p.loopStart + place.to), a = at - p.loopStart, b = end - p.loopStart;
        std::erase_if(pat->notes, [&](const Note& n) { return place.shows(n) && place.viewOf(n.start) >= a && place.viewOf(n.start) < b; });
        for (Note& n : pat->notes) if (place.shows(n) && place.viewOf(n.start) < a && place.viewOf(n.start) + n.length > a) n.length = a - place.viewOf(n.start);
        if (c)
            for (Note n : play(keys, m_bass ? bassKey(*c) : -1, m_rhythm, a, b, m_barTicks)) {
                n.start = place.patternTickOf(n.start);
                n.key = std::clamp(n.key - clip->transpose, 0, 127);
                pat->notes.push_back(n);
            }
        at = std::max(end, at + 1);
    }
    if (c) before = keys;
}

void ChordBoard::writeSlots(const std::vector<std::pair<Slot, Chord>>& what, const QString& label) {
    if (!m_track || what.empty()) return;
    auto& a = App::get();
    std::vector<int> before;
    for (int i = 0; i < int(m_slots.size()); ++i) if (m_slots[size_t(i)].start + m_slots[size_t(i)].length == what.front().first.start) before = keysOf(i);
    const int track = m_track;
    {
        auto g = a.project().lock();
        for (const auto& [slot, chord] : what) writeOne(a.project(), track, slot, &chord, before);
    }
    a.notifyChanged(false);
    emit a.notesChanged(0);
    a.commit(label);
}

void ChordBoard::choose(int option) {
    const auto all = harmony::options(m_root, m_scale, Kind(m_kind), nullptr);
    if (option < 0 || option >= int(all.size()) || m_selected >= int(m_slots.size())) return;
    const int slot = m_selected;
    writeSlots({ { m_slots[size_t(slot)], all[size_t(option)].chord } }, QStringLiteral("Chord"));
    sound(keysOf(slot), m_bass ? bassKey(all[size_t(option)].chord) : -1);
    m_selected = std::min(slot + 1, int(m_slots.size()) - 1);
    emit selectionChanged();
}

void ChordBoard::clear() {
    if (!m_track || m_selected >= int(m_slots.size()) || !m_slots[size_t(m_selected)].filled) return;
    auto& a = App::get();
    {
        auto g = a.project().lock();
        std::vector<int> none;
        writeOne(a.project(), m_track, m_slots[size_t(m_selected)], nullptr, none);
    }
    a.notifyChanged(false);
    emit a.notesChanged(0);
    a.commit(QStringLiteral("Clear a chord"));
}

QVariantList ChordBoard::melodies() const {
    QVariantList out;
    auto g = App::get().project().lock();
    const Project& p = App::get().project();
    const int from = p.loopStart, to = from + section::length(p);
    for (const Track& t : p.tracks) {
        if (t.id == m_track || pads::is(t) || !arranging::drumRole(t).isEmpty()) continue;
        const bool plays = std::any_of(p.clips.begin(), p.clips.end(), [&](const Clip& c) {
            if (c.track != t.id || c.muted || c.start >= to || c.start + c.length <= from) return false;
            const Pattern* pat = c.type == ClipType::Notes ? p.pattern(c.patternId) : nullptr;
            return c.type == ClipType::Audio || (pat && !pat->notes.empty());
        });
        if (plays) out << QVariantMap { { "track", t.id }, { "name", t.name } };
    }
    return out;
}

std::vector<Note> ChordBoard::melodyOf(int track) const {
    std::vector<Note> notes;
    std::vector<Clip> sung;
    int from, to;
    double bpm;
    {
        auto g = App::get().project().lock();
        const Project& p = App::get().project();
        from = p.loopStart;
        to = from + section::length(p);
        bpm = p.tempoAt(from);
        notes = arranging::songNotes(p, track);
        for (const Clip& c : p.clips) if (c.track == track && c.type == ClipType::Audio && !c.muted && c.start < to && c.start + c.length > from) sung.push_back(c);
    }
    for (const Clip& c : sung) {        // a voice: its notes are heard first
        const SamplePtr s = SampleCache::instance().get(c.audioPath);
        if (!s) continue;
        std::vector<float> mono(size_t(s->frames()));
        for (size_t i = 0; i < mono.size(); ++i) mono[i] = 0.5f * (s->left[i] + s->right[i]);
        for (const auto& h : transcriber::melody(mono, s->sampleRate)) {
            const auto place = warp::placesOf(c, { h.start }, bpm), end = warp::placesOf(c, { h.end }, bpm);
            if (place.empty()) continue;
            Note n;
            n.start = int(std::lround(place[0]));
            n.length = std::max(1, end.empty() ? c.start + c.length - n.start : int(std::lround(end[0])) - n.start);
            n.key = std::clamp(h.key + int(std::lround(c.pitch)), 0, 127);
            notes.push_back(n);
        }
    }
    std::erase_if(notes, [&](const Note& n) { return n.start + n.length <= from || n.start >= to; });
    for (Note& n : notes) n.start -= from;
    return notes;
}

void ChordBoard::under(int track) {
    if (!m_track || track == m_track) return;
    auto& a = App::get();
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    const std::vector<Note> melody = melodyOf(track);
    QGuiApplication::restoreOverrideCursor();
    if (melody.empty()) { emit a.statusMessage(QStringLiteral("No melody was heard on this track. It works with one note at a time: a voice, a whistle, a lead.")); return; }
    m_variant = track == m_melody ? m_variant + 1 : 0;
    m_melody = track;
    if (m_scale == ScaleType::None) {       // a song without a key takes the one of its melody
        const Home home = homeOf(melody);
        auto g = a.project().lock();
        a.project().scaleRoot = m_root = home.root;
        a.project().scale = m_scale = home.scale;
    }
    // One chord for each card: those that were split in two halves stay so
    std::vector<std::pair<Slot, Chord>> what;
    const auto whole = harmony::under(melody, m_bars, m_barTicks, m_barTicks, m_root, m_scale, Kind(m_kind), m_variant);
    const auto halves = harmony::under(melody, m_bars * 2, m_barTicks / 2, m_barTicks, m_root, m_scale, Kind(m_kind), m_variant);
    for (const Slot& s : m_slots) what.push_back({ s, s.length < m_barTicks ? halves[size_t(s.start / (m_barTicks / 2))] : whole[size_t(s.start / m_barTicks)] });
    m_selected = 0;
    writeSlots(what, QStringLiteral("Chords under a melody"));
    emit a.statusMessage(m_variant ? QStringLiteral("Other chords for the same melody.") : QStringLiteral("Chords that hold the notes of this melody. Ask again for other ones, or change the cards one by one."));
}

bool ChordBoard::isHalf(int slot) const { return slot >= 0 && slot < int(m_slots.size()) && m_slots[size_t(slot)].length < m_barTicks; }

void ChordBoard::split() {
    if (m_selected >= int(m_slots.size()) || isHalf(m_selected)) return;
    int start;
    { auto g = App::get().project().lock(); start = App::get().project().loopStart; }
    m_halves.insert(start + m_slots[size_t(m_selected)].start);
    reload();
    m_selected = std::min(m_selected + 1, int(m_slots.size()) - 1);     // the first half keeps its chord
    emit selectionChanged();
}

void ChordBoard::join() {
    if (!isHalf(m_selected)) return;
    int start;
    { auto g = App::get().project().lock(); start = App::get().project().loopStart; }
    const int bar = m_slots[size_t(m_selected)].start / m_barTicks * m_barTicks;
    const int first = m_slots[size_t(m_selected)].start == bar ? m_selected : m_selected - 1;
    const Slot kept = m_slots[size_t(first)].known ? m_slots[size_t(first)] : m_slots[size_t(m_selected)];
    m_halves.erase(start + bar);
    m_selected = first;
    if (kept.known) { Slot whole = kept; whole.start = bar; whole.length = m_barTicks; writeSlots({ { whole, kept.chord } }, QStringLiteral("One chord for the bar")); }
    reload();
}

void ChordBoard::applyMood(int mood) {
    if (!m_track || mood < 0 || mood >= int(progressions().size())) return;
    const Progression& progression = progressions()[size_t(mood)];
    auto& a = App::get();
    int start;
    {
        auto g = a.project().lock();
        // A song without a key takes the one of the progression; one that has a key keeps its root
        if (a.project().scale == ScaleType::None || isMajor(a.project().scale) != progression.major) a.project().scale = progression.major ? ScaleType::Major : ScaleType::Minor;
        start = a.project().loopStart;
    }
    std::vector<std::pair<Slot, Chord>> what;
    for (int bar = 0; bar < m_bars; ++bar) {
        m_halves.erase(start + bar * m_barTicks);
        Slot s;
        s.start = bar * m_barTicks;
        s.length = m_barTicks;
        Chord c = progression.chords[size_t(bar) % progression.chords.size()];
        c.root = (c.root + m_root) % 12;
        what.push_back({ s, c });
    }
    m_selected = 0;
    writeSlots(what, QStringLiteral("Chords: %1").arg(progression.mood));
    sound(keysOf(0), m_bass ? bassKey(what.front().second) : -1);
}

void ChordBoard::again(const QString& label) {
    std::vector<std::pair<Slot, Chord>> what;
    for (const Slot& s : m_slots) if (s.known) what.push_back({ s, s.chord });
    writeSlots(what, label);
}

void ChordBoard::setKind(int k) { k = std::clamp(k, 0, int(Kind::Count) - 1); if (k == m_kind) return; m_kind = k; emit selectionChanged(); }

void ChordBoard::setVoicing(int v) {
    v = std::clamp(v, 0, int(Voicing::Count) - 1);
    if (v == m_voicing) return;
    m_voicing = v;
    QSettings().setValue(QStringLiteral("chords/voicing"), v);
    emit playedChanged();
    again(QStringLiteral("Voicing of the chords"));
}

void ChordBoard::setRhythm(int r) {
    r = std::clamp(r, 0, rhythmCount() - 1);
    if (r == m_rhythm) return;
    m_rhythm = r;
    QSettings().setValue(QStringLiteral("chords/rhythm"), r);
    emit playedChanged();
    again(QStringLiteral("Rhythm of the chords"));
}

void ChordBoard::setOctave(int o) {
    o = std::clamp(o, -2, 2);
    if (o == m_octave) return;
    m_octave = o;
    QSettings().setValue(QStringLiteral("chords/octave"), o);
    emit playedChanged();
    again(QStringLiteral("Octave of the chords"));
}

void ChordBoard::setBass(bool on) {
    if (on == m_bass) return;
    m_bass = on;
    QSettings().setValue(QStringLiteral("chords/bass"), on);
    emit playedChanged();
    again(QStringLiteral("Bass of the chords"));
}

void ChordBoard::setKey(int root, int scale) {
    auto& a = App::get();
    { auto g = a.project().lock(); a.project().scaleRoot = std::clamp(root, 0, 11); a.project().scale = ScaleType(std::clamp(scale, 0, int(ScaleType::Count) - 1)); }
    a.commit(QStringLiteral("Key"));
    a.notifyChanged(false);
}

} // namespace halfstar
