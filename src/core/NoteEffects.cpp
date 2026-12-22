#include "NoteEffects.h"
#include "Extensions.h"
#include "Layers.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace halfstar {

int NoteClock::at(double ticks) const {
    return std::clamp(int(std::floor(ticks / ticksPerSample + EARLY)), 0, std::max(0, frames - 1));
}

float NoteProcessor::chance(int a, int b) const {
    uint32_t h = uint32_t(a) * 2654435761u ^ uint32_t(b) * 2246822519u ^ uint32_t(m_seed) * 3266489917u;
    h = (h ^ (h >> 15)) * 2246822519u;
    h = (h ^ (h >> 13)) * 3266489917u;
    h ^= h >> 16;
    return float(h >> 8) * (1.f / 16777216.f);
}

// ---------------------------------------------------------------------------
// The chain
// ---------------------------------------------------------------------------
constexpr size_t ROOM = 1024;       // events: the audio thread does not ask for memory

void NoteChain::sync(const std::vector<NoteSlot>& effects) {
    const bool same = effects.size() == m_links.size() && std::equal(effects.begin(), effects.end(), m_links.begin(), [](const NoteSlot& s, const Link& l) {
        return s.uid == l.uid && s.type == l.type && bool(l.processor) == bool(notefx::find(s.type));
    });
    if (same) return;
    std::vector<Link> before = std::move(m_links);
    m_links.clear();
    for (const NoteSlot& s : effects) {
        Link link { s.uid, s.type, !s.bypass, nullptr, notefx::paramsOf(s.type).size() };
        const auto it = std::find_if(before.begin(), before.end(), [&](const Link& l) { return l.uid == s.uid && l.type == s.type; });
        if (it != before.end()) link.processor = std::move(it->processor);
        if (const auto* type = notefx::find(s.type); type && !link.processor) {
            link.processor = type->create();
            link.processor->m_seed = s.uid;
        }
        m_links.push_back(std::move(link));
    }
    m_changed = true;
    for (auto* v : { &m_in, &m_out, &m_done }) v->reserve(ROOM);
    for (auto* v : { &m_down, &m_heard }) v->reserve(ROOM);
}

bool NoteChain::takeChanged(const std::vector<NoteSlot>& effects) {
    for (size_t i = 0; i < std::min(effects.size(), m_links.size()); ++i)
        if (m_links[i].on == effects[i].bypass) { m_links[i].on = !effects[i].bypass; m_changed = true; }
    if (!m_changed) return false;
    m_active = std::any_of(m_links.begin(), m_links.end(), [](const Link& l) { return l.on && l.processor; });
    reset();
    m_changed = false;
    return true;
}

void NoteChain::reset() {
    for (Link& l : m_links) if (l.processor) l.processor->reset();
    m_down.clear();
    m_heard.clear();
    m_release = false;
}

void NoteChain::releaseKeys() { m_release = true; }

void NoteChain::sort(std::vector<NoteEvent>& events) {
    std::stable_sort(events.begin(), events.end(), [](const NoteEvent& a, const NoteEvent& b) {
        return a.offset < b.offset || (a.offset == b.offset && !a.on && b.on);
    });
}

// Effects may play a key that is already down: it is let go first, and the release of the first
// note, when it comes, does not stop the second one
void NoteChain::guard(std::vector<NoteEvent>& events) {
    m_out.clear();
    for (NoteEvent e : events) {
        e.key = std::clamp(e.key, 0, 127);
        if (e.on) {
            if (const auto it = std::find_if(m_heard.begin(), m_heard.end(), [&](const Key& k) { return k.key == e.key; }); it != m_heard.end()) {
                m_out.push_back({ e.offset, false, it->key, 0.f, false, it->tag });
                m_heard.erase(it);
            }
            if (m_heard.size() >= ROOM) continue;
            m_heard.push_back({ e.voiceTag, e.key });
        } else {
            const auto it = std::find_if(m_heard.begin(), m_heard.end(), [&](const Key& k) { return k.tag == e.voiceTag; });
            if (it == m_heard.end()) continue;
            e.key = it->key;
            m_heard.erase(it);
        }
        m_out.push_back(e);
    }
    events.swap(m_out);
}

void NoteChain::process(std::vector<NoteEvent>& events, const std::vector<NoteSlot>& effects, const Part* parts, int count, NoteClock clock) {
    if (m_release) {
        m_release = false;
        for (const Key& k : m_down) events.push_back({ 0, false, k.key, 0.f, false, k.tag });
    }
    for (const NoteEvent& e : events) {
        std::erase_if(m_down, [&](const Key& k) { return k.tag == e.voiceTag; });
        if (e.on && m_down.size() < ROOM) m_down.push_back({ e.voiceTag, e.key });
    }
    m_done.clear();
    for (int i = 0; i < count; ++i) {
        const Part& part = parts[i];
        if (part.frames <= 0) continue;
        clock.tick = part.tick;
        clock.ticksPerSample = part.ticksPerSample;
        clock.frames = part.frames;
        clock.pass = part.pass;
        clock.now = m_now;
        // What the previous part left begins here: when the tempo changes, nothing falls between two parts
        const double early = NoteClock::EARLY * part.ticksPerSample;
        clock.jumped = clock.playing != m_wasPlaying || std::abs(part.tick - m_next) > 0.01;
        clock.from = clock.jumped ? part.tick - early : m_to;
        m_next = part.tick + part.frames * part.ticksPerSample;
        clock.to = m_to = m_next - early;
        m_wasPlaying = clock.playing;

        m_in.clear();
        for (const NoteEvent& e : events)
            if (e.offset >= part.at && (e.offset < part.at + part.frames || i + 1 == count)) {
                m_in.push_back(e);
                m_in.back().offset = std::min(e.offset - part.at, part.frames - 1);
            }
        // Begun and ended on the same sample: put in order, its end would come first and it would never end
        for (size_t i = 0; i < m_in.size(); ++i) {
            if (m_in[i].on) continue;
            for (size_t k = 0; k < i; ++k)
                if (m_in[k].on && m_in[k].voiceTag == m_in[i].voiceTag && m_in[k].offset == m_in[i].offset) {
                    if (m_in[i].offset + 1 < part.frames) ++m_in[i].offset;
                    else if (m_in[k].offset > 0) --m_in[k].offset;
                    else m_in[k].on = false;
                }
        }
        for (size_t l = 0; l < std::min(effects.size(), m_links.size()); ++l) {
            if (!m_links[l].on || !m_links[l].processor || effects[l].params.size() < m_links[l].params) continue;
            sort(m_in);
            m_out.clear();
            m_links[l].processor->process(m_in, m_out, effects[l].params, clock);
            m_in.swap(m_out);
        }
        sort(m_in);
        guard(m_in);
        for (NoteEvent& e : m_in) { e.offset += part.at; m_done.push_back(e); }
        m_now += part.frames * part.ticksPerSample;
    }
    events.assign(m_done.begin(), m_done.end());
}

// ---------------------------------------------------------------------------
// The effects of a project
// ---------------------------------------------------------------------------
namespace notefx {

const NoteEffectType* find(const QString& id) {
    for (const auto& t : Extensions::get().noteEffects) if (t.id == id) return &t;
    return nullptr;
}

const std::vector<ParamInfo>& paramsOf(const QString& id) {
    static const std::vector<ParamInfo> none;
    const auto* t = find(id);
    return t ? t->params : none;
}

QString nameOf(const NoteSlot& slot) {
    const auto* t = find(slot.type);
    return t ? t->name : slot.type;
}

NoteSlot make(Project& p, const QString& id) {
    NoteSlot s;
    s.uid = p.newId();
    s.type = id;
    s.params = defaultValues(paramsOf(id));
    return s;
}

// The notes of a clip as the instrument hears them, from the first tick of its pattern
static std::vector<Note> heard(const Project& p, const std::vector<NoteSlot>& effects, const Pattern& pattern, int start, int transpose) {
    constexpr int FRAMES = 128;
    constexpr double STEP = 1.0 / 16;       // ticks per "sample"
    const int length = std::max(TICKS_PER_STEP, pattern.length);

    struct Timed { double at; NoteEvent e; };
    std::vector<Timed> all;
    int tag = 1;
    for (const Note& n : pattern.notes) {
        if (n.mute || n.start >= length) continue;
        const bool late = pattern.swing > 0 && n.start % (2 * TICKS_PER_STEP) == TICKS_PER_STEP;
        const double at = n.start + (late ? pattern.swing * TICKS_PER_STEP * 0.66 : 0.0);
        const int rolls = std::max(1, n.roll);
        const double each = double(n.length) / rolls;
        for (int r = 0; r < rolls; ++r, ++tag) {
            const double on = at + r * each;
            const double off = on + std::max(1.0, each * (rolls > 1 ? 0.85 : n.marks & Note::Staccato ? 0.5 : 1.0));
            const float velocity = std::min(1.f, n.velocity * (rolls > 1 ? 0.75f + 0.25f * float(r + 1) / float(rolls) : 1.f) * (n.marks & Note::Accent ? 1.25f : 1.f));
            const int key = std::clamp(n.key + transpose, 0, 127);
            if (on >= length) continue;
            all.push_back({ on, { 0, true, key, velocity, n.slide, tag, false, n.pan, n.fine / 100.f } });
            all.push_back({ std::min(off, double(length)), { 0, false, key, 0.f, false, tag } });
        }
    }
    std::stable_sort(all.begin(), all.end(), [](const Timed& a, const Timed& b) { return a.at < b.at; });

    NoteChain chain;
    chain.sync(effects);
    chain.takeChanged(effects);
    NoteClock clock;
    clock.playing = true;
    clock.scaleRoot = p.scaleRoot;
    clock.scale = p.scale;
    clock.barTicks = p.meter.barTicks();
    clock.ticksPerSecond = p.tempoAt(start) / 60.0 * PPQ;

    std::vector<Note> out;
    std::map<int, size_t> open;
    std::vector<NoteEvent> events;
    size_t next = 0;
    for (double t = 0; t < length; t += FRAMES * STEP) {
        events.clear();
        for (; next < all.size() && all[next].at < t + FRAMES * STEP; ++next) {
            events.push_back(all[next].e);
            events.back().offset = std::clamp(int(std::lround((all[next].at - t) / STEP)), 0, FRAMES - 1);
        }
        NoteChain::sort(events);
        const NoteChain::Part part { 0, FRAMES, start + t, STEP, 1 };
        chain.process(events, effects, &part, 1, clock);
        for (const NoteEvent& e : events) {
            const int tick = int(std::lround(t + e.offset * STEP));
            if (e.on && tick < length) {
                Note n;
                n.start = tick;
                n.length = length - tick;       // until its release
                n.key = e.key;
                n.velocity = std::clamp(e.velocity, 0.01f, 1.f);
                n.slide = e.slide;
                n.pan = e.pan;
                n.fine = std::clamp(e.tune * 100.f, -Note::MAX_FINE, Note::MAX_FINE);
                open[e.voiceTag] = out.size();
                out.push_back(n);
            } else if (const auto it = open.find(e.voiceTag); !e.on && it != open.end()) {
                Note& n = out[it->second];
                n.length = std::max(1, std::min(tick, length) - n.start);
                open.erase(it);
            }
        }
    }
    return out;
}

int write(Project& p, int trackId) {
    Track* t = p.track(trackId);
    if (!t || t->noteEffects.empty()) return 0;
    layers::takeNotes(p, trackId, true);        // a layer: what it hears becomes its own
    const std::vector<NoteSlot> effects = t->noteEffects;
    int count = 0;
    // Clips that play the same notes, at the same pitch, get the same new notes
    std::map<std::pair<int, int>, int> made;
    for (Clip& c : p.clips) {
        if (c.track != trackId || c.type != ClipType::Notes) continue;
        const std::pair<int, int> source { c.patternId, c.transpose };
        if (const auto it = made.find(source); it == made.end()) {
            const Pattern* from = p.pattern(c.patternId);
            if (!from) continue;
            Pattern n;
            n.id = p.newId();
            n.length = from->length;
            n.notes = heard(p, effects, *from, c.start - c.offset, c.transpose);
            made[source] = n.id;
            p.patterns.push_back(std::move(n));
        }
        c.patternId = made[source];
        c.transpose = 0;
        ++count;
    }
    t->noteEffects.clear();
    p.removeUnusedPatterns();
    p.pruneLinks();
    ++p.structureVersion;
    return count;
}

} // namespace notefx

} // namespace halfstar
