#include "ProjectDoc.h"
#include "Project.h"

#include <algorithm>
#include <map>
#include <set>
#include <vector>

namespace halfstar::doc {

static const QStringList& leftOut() {
    static const QStringList l { "nextId", "loopStart", "loopEnd", "looping", "reference", "tracks", "patterns", "clips", "master", "lyrics" };
    return l;
}

// ---------------------------------------------------------------------------
// Project -> list
// ---------------------------------------------------------------------------
// Which tracks are frozen is up to each person: it changes nothing to what is heard
static bool personal(const QString& key) { return key == QLatin1String("frozen") || key == QLatin1String("frozenKey"); }

static void putStrip(Doc& d, const QString& at, const QJsonObject& o) {
    for (auto it = o.begin(); it != o.end(); ++it)
        if (it.key() != QLatin1String("effects") && !personal(it.key())) d.insert(at + it.key(), it.value());
    QJsonArray order;
    for (const auto& v : o["effects"].toArray()) {
        const QString uid = QString::number(v.toObject()["uid"].toInt());
        d.insert(at + QStringLiteral("fx/") + uid, v);
        order.append(uid.toInt());
    }
    d.insert(at + QStringLiteral("fxorder"), order);
}

Doc flatten(const QJsonObject& p) {
    Doc d;
    for (auto it = p.begin(); it != p.end(); ++it)
        if (!leftOut().contains(it.key())) d.insert(QStringLiteral("s/") + it.key(), it.value());
    putStrip(d, QStringLiteral("m/"), p["master"].toObject());
    QJsonArray tracks, clips;
    for (const auto& v : p["tracks"].toArray()) {
        const QJsonObject o = v.toObject();
        putStrip(d, QStringLiteral("t/%1/").arg(o["id"].toInt()), o);
        tracks.append(o["id"].toInt());
    }
    for (const auto& v : p["patterns"].toArray()) {
        const QJsonObject o = v.toObject();
        const QString at = QStringLiteral("n/%1/").arg(o["id"].toInt());
        for (auto it = o.begin(); it != o.end(); ++it) if (it.key() != QLatin1String("notes")) d.insert(at + it.key(), it.value());
        for (const auto& n : o["notes"].toArray()) {
            const QJsonArray a = n.toArray();
            QString key = QStringLiteral("%1k/%2:%3").arg(at).arg(a[0].toInt()).arg(a[2].toInt());
            while (d.contains(key)) key += QLatin1Char('+');        // two notes at the same place
            d.insert(key, n);
        }
    }
    for (const auto& v : p["clips"].toArray()) {
        const QJsonObject o = v.toObject();
        const QString at = QStringLiteral("c/%1/").arg(o["id"].toInt());
        for (auto it = o.begin(); it != o.end(); ++it) d.insert(at + it.key(), it.value());
        clips.append(o["id"].toInt());
    }
    if (p.contains(QStringLiteral("lyrics"))) {
        QJsonArray lines;
        for (const auto& v : p["lyrics"].toArray()) {
            const int id = v.toArray()[0].toInt();
            d.insert(QStringLiteral("l/%1").arg(id), v);
            lines.append(id);
        }
        d.insert(QStringLiteral("o/lyrics"), lines);
    }
    d.insert(QStringLiteral("o/tracks"), tracks);
    d.insert(QStringLiteral("o/clips"), clips);
    return d;
}

// ---------------------------------------------------------------------------
// List -> project
// ---------------------------------------------------------------------------
namespace {
struct Thing {          // a track, a pattern, a clip or the master being put back together
    QJsonObject o;
    std::map<int, QJsonValue> effects;
    QJsonArray effectOrder;
    std::vector<QJsonValue> notes;
};
// In the given order, then what the order does not know
template <class T, class F> void inOrder(const std::map<int, T>& things, const QJsonArray& order, F add) {
    std::set<int> done;
    for (const auto& v : order) if (const auto it = things.find(v.toInt()); it != things.end() && done.insert(it->first).second) add(it->second);
    for (const auto& [id, t] : things) if (!done.count(id)) add(t);
}
} // namespace

static QJsonObject strip(const Thing& t) {
    QJsonObject o = t.o;
    QJsonArray fx;
    inOrder(t.effects, t.effectOrder, [&](const QJsonValue& e) { if (fx.size() < MAX_EFFECTS_PER_TRACK) fx.append(e); });
    o["effects"] = fx;
    return o;
}

QJsonObject build(const Doc& d, const QJsonObject& mine) {
    QJsonObject p;
    for (const char* k : { "nextId", "loopStart", "loopEnd", "looping", "reference" }) if (mine.contains(QLatin1String(k))) p[QLatin1String(k)] = mine[QLatin1String(k)];
    Thing master;
    std::map<int, Thing> tracks, patterns, clips;
    std::map<int, QJsonValue> lyrics;
    for (auto it = d.begin(); it != d.end(); ++it) {
        const QStringList k = it.key().split(QLatin1Char('/'));
        if (k.size() < 2) continue;
        if (k[0] == QLatin1String("s")) { if (!leftOut().contains(k[1])) p[k[1]] = it.value(); continue; }
        if (k[0] == QLatin1String("l")) { lyrics[k[1].toInt()] = it.value(); continue; }
        Thing* t = nullptr;
        int at = 2;
        if (k[0] == QLatin1String("m")) { t = &master; at = 1; }
        else if (k.size() < 3) continue;
        else if (k[0] == QLatin1String("t")) t = &tracks[k[1].toInt()];
        else if (k[0] == QLatin1String("n")) t = &patterns[k[1].toInt()];
        else if (k[0] == QLatin1String("c")) t = &clips[k[1].toInt()];
        if (!t) continue;
        const QString& field = k[at];
        if (k.size() > at + 1) {
            if (field == QLatin1String("fx")) t->effects[k[at + 1].toInt()] = it.value();
            else if (field == QLatin1String("k")) t->notes.push_back(it.value());
        } else if (field == QLatin1String("fxorder")) t->effectOrder = it.value().toArray();
        else t->o[field] = it.value();
    }
    // Something whose id is gone was removed, whatever was still being changed in it
    const auto real = [](std::map<int, Thing>& m) { std::erase_if(m, [](const auto& e) { return !e.second.o.contains(QStringLiteral("id")) || e.second.o["id"].toInt() != e.first || e.first <= 0; }); };
    real(tracks); real(patterns); real(clips);

    const auto isBus = [&](int id) { const auto it = tracks.find(id); return it != tracks.end() && it->second.o["kind"].toInt() == int(TrackKind::Bus); };
    QJsonArray list;
    inOrder(tracks, d.value(QStringLiteral("o/tracks")).toArray(), [&](const Thing& t) {
        QJsonObject o = strip(t);
        if (const int out = o["output"].toInt(); out != MASTER_ID && out != NO_OUTPUT && !isBus(out)) o["output"] = MASTER_ID;
        if (const int from = o["source"].toInt(); from > 0 && !tracks.contains(from)) o.remove(QStringLiteral("source"));
        if (o.contains(QStringLiteral("sends"))) {
            QJsonArray sends;
            for (const auto& s : o["sends"].toArray()) if (isBus(s.toObject()["target"].toInt())) sends.append(s);
            if (sends.isEmpty()) o.remove(QStringLiteral("sends")); else o["sends"] = sends;
        }
        for (const auto& v : mine["tracks"].toArray())
            if (const QJsonObject own = v.toObject(); own["id"] == o["id"]) for (auto it = own.begin(); it != own.end(); ++it) if (personal(it.key())) o[it.key()] = it.value();
        list.append(o);
    });
    p["tracks"] = list;
    p["master"] = strip(master);
    list = {};
    for (const auto& [id, t] : patterns) {
        QJsonObject o = t.o;
        QJsonArray notes;
        std::vector<QJsonValue> sorted = t.notes;
        std::stable_sort(sorted.begin(), sorted.end(), [](const QJsonValue& a, const QJsonValue& b) {
            const QJsonArray x = a.toArray(), y = b.toArray();
            return x[0].toInt() != y[0].toInt() ? x[0].toInt() < y[0].toInt() : x[2].toInt() < y[2].toInt();
        });
        for (const auto& n : sorted) notes.append(n);
        o["notes"] = notes;
        list.append(o);
    }
    p["patterns"] = list;
    list = {};
    inOrder(clips, d.value(QStringLiteral("o/clips")).toArray(), [&](const Thing& c) {
        if (const int on = c.o["track"].toInt(); on != MASTER_ID && !tracks.count(on)) return;      // (what moves the master is on it)
        if (c.o["type"].toInt() == int(ClipType::Notes) && !patterns.count(c.o["pattern"].toInt())) return;
        list.append(c.o);
    });
    p["clips"] = list;
    list = {};
    inOrder(lyrics, d.value(QStringLiteral("o/lyrics")).toArray(), [&](const QJsonValue& l) { if (l.isArray()) list.append(l); });
    if (!list.isEmpty()) p["lyrics"] = list;
    return p;
}

// ---------------------------------------------------------------------------
// Changes
// ---------------------------------------------------------------------------
Changes diff(const Doc& from, const Doc& to) {
    Changes c;
    auto a = from.begin(), b = to.begin();
    while (a != from.end() || b != to.end()) {
        if (b == to.end() || (a != from.end() && a.key() < b.key())) { c.insert(a.key(), QJsonValue(QJsonValue::Undefined)); ++a; }
        else if (a == from.end() || b.key() < a.key()) { c.insert(b.key(), b.value()); ++b; }
        else { if (a.value() != b.value()) c.insert(b.key(), b.value()); ++a; ++b; }
    }
    return c;
}

void apply(Doc& d, const Changes& c) {
    for (auto it = c.begin(); it != c.end(); ++it) {
        if (it.value().isUndefined()) d.remove(it.key());
        else d.insert(it.key(), it.value());
    }
}

void append(Changes& c, const Changes& more) {
    for (auto it = more.begin(); it != more.end(); ++it) c.insert(it.key(), it.value());
}

QJsonArray toJson(const Changes& c) {
    QJsonArray a;
    for (auto it = c.begin(); it != c.end(); ++it)
        a.append(it.value().isUndefined() ? QJsonArray { it.key() } : QJsonArray { it.key(), it.value() });
    return a;
}

Changes changesFromJson(const QJsonArray& a) {
    Changes c;
    for (const auto& v : a) {
        const QJsonArray e = v.toArray();
        if (const QString key = e[0].toString(); !key.isEmpty() && key.size() < 200) c.insert(key, e.size() > 1 ? e[1] : QJsonValue(QJsonValue::Undefined));
    }
    return c;
}

} // namespace halfstar::doc
