#include "PluginOutputs.h"

namespace halfstar::outputs {

std::vector<int> of(const Project& p, int id) {
    std::vector<int> out;
    if (id > 0) for (const Track& t : p.tracks) if (t.outputOf == id) out.push_back(t.id);
    return out;
}

int find(const Project& p, int id, int pair) {
    if (id > 0) for (const Track& t : p.tracks) if (t.outputOf == id && t.outputPair == pair) return t.id;
    return 0;
}

int add(Project& p, int id, int pair, const QString& name) {
    const Track* t = id > 0 ? p.track(id) : nullptr;
    if (!t || !t->isInstrument() || pair < 1) return 0;
    Track bus;
    bus.id = p.newId();
    bus.kind = TrackKind::Bus;
    bus.name = p.uniqueTrackName(name);
    bus.color = t->color;
    bus.output = t->output;         // in the same group
    bus.outputOf = id;
    bus.outputPair = pair;
    int last = p.trackIndex(id);
    for (const int b : of(p, id)) if (p.trackIndex(b) == last + 1) ++last;
    p.insertTrack(last + 1, bus);
    return bus.id;
}

void repair(Project& p) {
    for (Track& t : p.tracks) {
        if (!t.outputOf) continue;
        const Track* from = p.track(t.outputOf);
        if (t.kind != TrackKind::Bus || t.outputPair < 1 || !from || !from->isInstrument()) t.outputOf = t.outputPair = 0;
    }
}

} // namespace halfstar::outputs
