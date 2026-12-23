#pragma once
// The note effects of Halfstar Studio (see core/NoteEffects.h for how they work)
#include "core/NoteEffects.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace halfstar::notefx {

NoteEffectType arpeggiator();
NoteEffectType chord();
NoteEffectType strum();
NoteEffectType guitarist();
NoteEffectType scale();
NoteEffectType echo();
NoteEffectType velocity();
NoteEffectType humanize();
NoteEffectType keyRange();

// --- Settings ---
inline ParamInfo choice(const QString& group, const QString& name, const QStringList& choices, int def, const QString& help) {
    return { name, 0, float(choices.size() - 1), float(def), ParamKind::Choice, {}, choices, group, help };
}
inline ParamInfo whole(const QString& group, const QString& name, int min, int max, int def, const QString& help, const QString& unit = {}) {
    return { name, float(min), float(max), float(def), ParamKind::Int, unit, {}, group, help };
}
inline ParamInfo percent(const QString& group, const QString& name, float min, float max, float def, const QString& help) {
    return { name, min, max, def, ParamKind::Linear, QStringLiteral("%"), {}, group, help };
}
inline ParamInfo millis(const QString& group, const QString& name, float max, float def, const QString& help) {
    return { name, 0, max, def, ParamKind::Linear, QStringLiteral("ms"), {}, group, help };
}
inline ParamInfo toggle(const QString& group, const QString& name, const QString& help) { return { name, 0, 1, 0, ParamKind::Bool, {}, {}, group, help }; }

inline const QStringList& rateNames() {
    static const QStringList names { "1/1", "1/2", "1/2 triplet", "1/4", "1/4 triplet", "1/8 dotted", "1/8", "1/8 triplet", "1/16 dotted", "1/16", "1/16 triplet", "1/32", "1/32 triplet" };
    return names;
}
inline int rateTicks(float value) {
    static const int ticks[] = { 384, 192, 128, 96, 64, 72, 48, 32, 36, 24, 16, 12, 8 };
    return ticks[std::clamp(int(value + 0.5f), 0, 12)];
}

// Notes that wait for their moment, in NoteClock::now
class Later {
public:
    Later() { m_events.reserve(ROOM); }
    void clear() { m_events.clear(); }
    void add(double now, const NoteEvent& e) { if (m_events.size() < ROOM) m_events.push_back({ now, e }); }
    // What falls in this part of the song
    void flush(std::vector<NoteEvent>& out, const NoteClock& clock) {
        const double end = clock.toNow(clock.to);
        std::erase_if(m_events, [&](const Event& x) {
            if (x.now >= end) return false;
            out.push_back(x.e);
            out.back().offset = clock.sampleOfNow(x.now);
            return true;
        });
    }
private:
    static constexpr size_t ROOM = 1024;
    struct Event { double now; NoteEvent e; };
    std::vector<Event> m_events;
};

} // namespace halfstar::notefx
