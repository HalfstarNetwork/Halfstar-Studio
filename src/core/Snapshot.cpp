#include "Snapshot.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <algorithm>

namespace halfstar {

static QByteArray text(const QJsonObject& o) { return QJsonDocument(o).toJson(QJsonDocument::Compact); }
static QJsonObject read(const QByteArray& t) { return QJsonDocument::fromJson(t).object(); }
static bool same(const QByteArray& a, const QByteArray& b) { return a.constData() == b.constData() || a == b; }

bool Snapshot::operator==(const Snapshot& o) const {
    return same(song, o.song) && std::equal(patterns.begin(), patterns.end(), o.patterns.begin(), o.patterns.end(),
                                            [](const auto& a, const auto& b) { return a.first == b.first && same(a.second, b.second); });
}

QJsonObject Snapshot::json() const {
    QJsonObject o = read(song);
    QJsonArray list;
    for (const auto& [id, t] : patterns) list.append(read(t));
    o["patterns"] = list;
    return o;
}

Snapshot Snapshots::take(const Project& p) {
    Project copy;
    std::vector<int> order;
    std::vector<Pattern> changed;
    {
        auto g = p.lock();
        p.copyTo(copy, false);
        order.reserve(p.patterns.size());
        for (const Pattern& pattern : p.patterns) {
            order.push_back(pattern.id);
            if (const auto it = m_known.constFind(pattern.id); it == m_known.constEnd() || !(it->pattern == pattern)) changed.push_back(pattern);
        }
    }
    for (Pattern& pattern : changed) {
        const QByteArray t = text(patternToJson(pattern));
        const int id = pattern.id;
        m_known.insert(id, { std::move(pattern), t });
    }
    Snapshot s;
    s.song = text(copy.toJson());
    s.patterns.reserve(order.size());
    for (const int id : order) s.patterns.push_back({ id, m_known.value(id).text });
    if (size_t(m_known.size()) > 2 * order.size() + 64) {   // those that were deleted long ago
        std::sort(order.begin(), order.end());
        m_known.removeIf([&](auto it) { return !std::binary_search(order.begin(), order.end(), it.key()); });
    }
    return s;
}

void Snapshots::restore(Project& p, const Snapshot& s) const {
    Project next;
    if (!next.fromJson(read(s.song))) return;
    next.patterns.reserve(s.patterns.size());
    for (const auto& [id, t] : s.patterns) {
        const auto it = m_known.constFind(id);
        next.patterns.push_back(it != m_known.constEnd() && same(it->text, t) ? it->pattern : patternFromJson(read(t)));
    }
    p.adopt(next);
}

} // namespace halfstar
