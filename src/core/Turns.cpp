#include "Turns.h"

#include <algorithm>

namespace halfstar::turns {

const std::vector<Turn>& all() {
    static const std::vector<Turn> list = [] {
        std::vector<Turn> t { { 1, 1 }, { 0, 1 }, { 0, 2 } };
        for (const int every : { 2, 3, 4 }) for (int turn = 1; turn <= every; ++turn) t.push_back({ every, turn });
        t.push_back({ 8, 1 });
        t.push_back({ 8, 8 });
        return t;
    }();
    return list;
}

int indexOf(const Note& n) {
    const auto& list = all();
    const auto it = std::find(list.begin(), list.end(), Turn { n.every, n.turn });
    return it == list.end() ? 0 : int(it - list.begin());
}

void set(Note& n, const Turn& t) {
    n.every = t.every;
    n.turn = t.turn;
}

QString shortName(int every, int turn) {
    if (every == 1) return {};
    if (!every) return turn == 1 ? QStringLiteral("1st") : QStringLiteral("not 1st");
    return QStringLiteral("%1:%2").arg(turn).arg(every);
}

QString name(int every, int turn) {
    if (every == 1) return QStringLiteral("Every time");
    if (!every) return turn == 1 ? QStringLiteral("Only the first time") : QStringLiteral("Every time but the first");
    if (every == 2) return turn == 1 ? QStringLiteral("One time out of two") : QStringLiteral("The other time out of two");
    if (turn == every) return QStringLiteral("The last of %1 times").arg(every);
    const QString place = turn == 1 ? QStringLiteral("first") : turn == 2 ? QStringLiteral("second") : turn == 3 ? QStringLiteral("third") : QStringLiteral("%1th").arg(turn);
    return QStringLiteral("The %1 of %2 times").arg(place).arg(every);
}

// The linked copy that comes just before a clip, or just after it. Called by the audio thread: nothing is allocated
static const Clip* neighbour(const Project& p, const Clip& c, bool after) {
    for (const Clip& o : p.clips)
        if (o.type == ClipType::Notes && o.track == c.track && o.patternId == c.patternId && o.length > 0 && (after ? o.start == c.start + c.length : o.start + o.length == c.start)) return &o;
    return nullptr;
}

int timesBefore(const Project& p, const Clip& c, int rep, int loops) {
    const Pattern* pattern = p.pattern(c.patternId);
    if (!pattern) return rep;
    const int period = std::max(TICKS_PER_STEP, pattern->length);
    int times = rep;
    const Clip* first = &c;
    // (the second half of a clip that was cut goes on with the count of the first by itself)
    while (first->offset < period) {
        const Clip* before = neighbour(p, *first, false);
        if (!before) break;
        const int heard = before->offset + before->length;
        times += heard % period == first->offset ? heard / period : (heard + period - 1) / period;
        first = before;
    }
    if (loops <= 0) return times;
    // Each time the section starts again, as many more as it holds
    int end = c.start + c.length;
    for (const Clip* next = neighbour(p, c, true); next && end < p.loopEnd; next = neighbour(p, *next, true)) end = next->start + next->length;
    const int there = std::min(end, p.loopEnd) - std::max(first->start, p.loopStart);
    return times + loops * std::max(1, (there + period - 1) / period);
}

} // namespace halfstar::turns
