#include "Routing.h"

namespace halfstar {

int Routing::sendSlot(const Project& project, int from, const Send& send) const {
    const int to = project.trackIndex(send.target) + 1;
    if (to <= 0 || to >= MAX_SLOTS || project.tracks[size_t(to - 1)].kind != TrackKind::Bus) return -1;
    return m_rank[size_t(to)] > m_rank[size_t(from)] ? to : -1;
}

bool Routing::open(int from, int to) const {
    // Heard: what comes from a track in solo, and what goes to a bus in solo
    return !m_anySolo || m_solo[size_t(from)] || m_fromSolo[size_t(from)] || m_toSolo[size_t(to)];
}

void Routing::update(const Project& project, const std::array<int, MAX_SLOTS>& latency, const std::array<int, MAX_SLOTS>& shift, const std::vector<Ear>& ears,
                     const std::array<bool, MAX_SLOTS>& canWait, int count) {
    const auto& tracks = project.tracks;
    m_latency = latency;
    m_shift = shift;
    m_rank.fill(0);
    m_output.fill(0);
    m_arrival.fill(0);
    m_solo.fill(false);
    m_fromSolo.fill(false);
    m_toSolo.fill(false);
    m_anySolo = false;
    m_maxRank = 0;

    // Rank of each slot: a bus comes after every bus that feeds it. The passes are bounded, and
    // a route that does not go to a higher rank is ignored, so a loop cannot run away.
    for (int s = 1; s < count; ++s) {
        const Track& t = tracks[size_t(s - 1)];
        m_solo[size_t(s)] = t.solo;
        m_anySolo |= t.solo;
        // The output of a plugin is a source, as the plugin itself: nothing else goes there
        if (t.kind == TrackKind::Bus && !t.outputOf) { m_rank[size_t(s)] = 1; m_maxRank = 1; }
    }
    for (int pass = 0; pass < 8 && m_maxRank > 0; ++pass) {
        bool moved = false;
        for (int s = 1; s < count; ++s) {
            const Track& t = tracks[size_t(s - 1)];
            if (t.kind != TrackKind::Bus || t.outputOf) continue;
            const auto feeds = [&](int target) {
                const int d = target == MASTER_ID ? 0 : project.trackIndex(target) + 1;
                if (d <= 0 || d >= count || d == s || m_rank[size_t(d)] == 0 || m_rank[size_t(d)] > m_rank[size_t(s)]) return;
                m_rank[size_t(d)] = m_rank[size_t(s)] + 1;
                m_maxRank = std::max(m_maxRank, m_rank[size_t(d)]);
                moved = true;
            };
            feeds(t.output);
            for (const auto& send : t.sends) feeds(send.target);
        }
        if (!moved) break;
    }
    for (int s = 1; s < count; ++s) {
        const Track& t = tracks[size_t(s - 1)];
        // Not heard, but in solo it is: that is how one listens to it
        if (t.output == NO_OUTPUT && !t.solo) { m_output[size_t(s)] = -1; continue; }
        const int d = t.output == MASTER_ID ? 0 : project.trackIndex(t.output) + 1;
        if (d > 0 && d < count && tracks[size_t(d - 1)].kind == TrackKind::Bus && m_rank[size_t(d)] > m_rank[size_t(s)]) m_output[size_t(s)] = d;
    }

    // An instrument in solo is heard with all its outputs
    m_muted.fill(false);
    for (int s = 1; s < count; ++s) {
        const Track& t = tracks[size_t(s - 1)];
        m_muted[size_t(s)] = t.muted;
        if (const Track* from = t.outputOf ? project.track(t.outputOf) : nullptr) {
            m_fromSolo[size_t(s)] = from->solo;
            m_muted[size_t(s)] |= from->muted;
        }
    }

    const auto eachEdge = [&](int s, auto&& fn) {
        if (m_output[size_t(s)] >= 0) fn(m_output[size_t(s)]);
        for (const auto& send : tracks[size_t(s - 1)].sends)
            if (const int d = sendSlot(project, s, send); d > 0) fn(d);
    };
    // With the stream: what carries a track in solo
    for (int r = 0; r <= m_maxRank; ++r)
        for (int s = 1; s < count; ++s) {
            if (m_rank[size_t(s)] != r) continue;
            if (m_solo[size_t(s)] || m_fromSolo[size_t(s)]) eachEdge(s, [&](int d) { m_fromSolo[size_t(d)] = true; });
        }
    // When each signal arrives, then what has to wait for what it listens to, until everything is in time
    const auto arrive = [&] {
        for (int r = 0; r <= m_maxRank; ++r)
            for (int s = 1; s < count; ++s)
                if (m_rank[size_t(s)] == r) eachEdge(s, [&](int d) { m_arrival[size_t(d)] = std::max(m_arrival[size_t(d)], departure(s)); });
    };
    // Two tracks that listen to each other cannot wait for each other
    const auto leads = [&](int from, int to) {
        std::array<bool, MAX_SLOTS> seen {};
        std::array<int, MAX_SLOTS> next {};
        int known = 0;
        const auto see = [&](int s) { if (!seen[size_t(s)]) { seen[size_t(s)] = true; next[size_t(known++)] = s; } };
        see(from);
        for (int i = 0; i < known && !seen[size_t(to)]; ++i) {
            const int s = next[size_t(i)];
            if (s > 0) eachEdge(s, see);
            for (const Ear& e : ears) if (e.from == s) see(e.to);
        }
        return seen[size_t(to)];
    };
    arrive();
    for (int pass = 0; pass < 16; ++pass) {
        bool moved = false;
        for (const Ear& e : ears) {
            if (!canWait[size_t(e.to)]) continue;
            int wait = departure(e.from) - (m_arrival[size_t(e.to)] + e.ahead - m_shift[size_t(e.to)]);
            if (!ready(e.from, e.to)) wait += BLOCK;        // it is not mixed yet
            if (wait <= 0 || leads(e.to, e.from)) continue;
            m_arrival[size_t(e.to)] += wait;
            moved = true;
        }
        if (!moved) break;
        arrive();
    }
    // Against the stream: what leads to a bus in solo
    if (!m_anySolo) return;
    for (int r = m_maxRank; r >= 1; --r)
        for (int s = 1; s < count; ++s) {
            if (m_rank[size_t(s)] != r) continue;
            if (m_solo[size_t(s)]) m_toSolo[size_t(s)] = true;
            eachEdge(s, [&](int d) { if (d > 0 && m_toSolo[size_t(d)]) m_toSolo[size_t(s)] = true; });
        }
}

} // namespace halfstar
