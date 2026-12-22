#include "Feel.h"
#include "audio/Sample.h"
#include "core/Arranging.h"
#include "core/StepTools.h"
#include "core/Warp.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <algorithm>
#include <cmath>

namespace halfstar::feel {

namespace {

constexpr float MOST = float(steps::MOST_OFF);

// percent: where the second of two sixteenth notes falls; 50 is straight, 66 is a triplet
Feel swing(int percent) {
    Feel f { QStringLiteral("Swing %1 %").arg(percent), {}, {} };
    for (int s = 0; s < 16; ++s) {
        f.late.push_back(s % 2 ? float(2 * TICKS_PER_STEP * percent) / 100.f - float(TICKS_PER_STEP) : 0.f);
        f.loud.push_back(s % 4 == 0 ? 1.1f : s % 2 ? 0.85f : 1.f);
    }
    return f;
}

float average(const std::vector<float>& v) {
    float sum = 0;
    for (const float x : v) sum += x;
    return v.empty() ? 0.f : sum / float(v.size());
}

} // namespace

const std::vector<Feel>& known() {
    static const std::vector<Feel> all = {
        { "Straight", std::vector<float>(16, 0.f), std::vector<float>(16, 1.f) },
        swing(54), swing(58), swing(62), swing(66),
        { "Laid back", { 0, 2, 1, 2, 4, 2, 1, 2, 0, 2, 1, 2, 4, 2, 1, 2 }, { 1.1f, 0.8f, 0.95f, 0.8f, 1.15f, 0.8f, 0.95f, 0.8f, 1.05f, 0.8f, 0.95f, 0.8f, 1.15f, 0.8f, 0.95f, 0.85f } },
        { "Pushed", { 0, -1, -2, -1, -1, -1, -2, -2, 0, -1, -2, -1, -1, -1, -2, -3 }, { 1.1f, 0.85f, 1.05f, 0.85f, 1, 0.85f, 1.05f, 0.85f, 1.1f, 0.85f, 1.05f, 0.85f, 1, 0.85f, 1.05f, 0.95f } },
        { "Unsteady", { 0, 4, -1, 6, 3, 5, 1, 7, 0, 3, -2, 6, 4, 6, 0, 5 }, { 1.1f, 0.7f, 0.9f, 0.85f, 1.1f, 0.65f, 1, 0.8f, 1, 0.75f, 0.9f, 0.9f, 1.15f, 0.7f, 0.95f, 0.8f } },
    };
    return all;
}

Feel fromHits(const std::vector<Hit>& hits, int from, int length, int barTicks) {
    Feel out;
    const int bars = length >= 2 * barTicks ? 2 : 1, count = std::max(1, bars * barTicks / TICKS_PER_STEP);
    std::vector<std::vector<float>> late(static_cast<size_t>(count)), loud(static_cast<size_t>(count));
    std::vector<float> levels;
    for (const Hit& h : hits) {
        const double at = h.tick - from;
        const int step = int(std::lround(at / TICKS_PER_STEP));
        const float off = float(at - step * TICKS_PER_STEP);
        // Between two steps it belongs to neither: a roll, a triplet
        if (std::abs(off) > MOST - 1.5f) continue;
        const size_t s = size_t(((step % count) + count) % count);
        late[s].push_back(off);
        loud[s].push_back(h.loud);
        levels.push_back(h.loud);
    }
    if (levels.size() < 3) return out;
    // A recording that begins a hair late is late all along: the beats say where the grid is
    std::vector<float> beats;
    for (int s = 0; s < count; s += barTicks / TICKS_PER_STEP) beats.insert(beats.end(), late[size_t(s)].begin(), late[size_t(s)].end());
    if (beats.empty()) for (int s = 0; s < count; s += 4) beats.insert(beats.end(), late[size_t(s)].begin(), late[size_t(s)].end());
    const float origin = average(beats), usual = std::max(1e-6f, average(levels));
    // On the beat, between two beats, and the sixteenth notes in between
    const auto kind = [](int s) { return s % 4 == 0 ? 0 : s % 2 == 0 ? 1 : 2; };
    std::vector<float> lateOf[3], loudOf[3];
    for (int s = 0; s < count; ++s) {
        lateOf[kind(s)].insert(lateOf[kind(s)].end(), late[size_t(s)].begin(), late[size_t(s)].end());
        loudOf[kind(s)].insert(loudOf[kind(s)].end(), loud[size_t(s)].begin(), loud[size_t(s)].end());
    }
    for (int s = 0; s < count; ++s) {
        const auto& l = late[size_t(s)].empty() ? lateOf[kind(s)] : late[size_t(s)];
        const auto& v = loud[size_t(s)].empty() ? loudOf[kind(s)] : loud[size_t(s)];
        out.late.push_back(l.empty() ? 0.f : std::clamp(average(l) - origin, -MOST, MOST));
        out.loud.push_back(v.empty() ? 1.f : std::clamp(average(v) / usual, 0.3f, 1.6f));
    }
    return out;
}

std::vector<Hit> hitsOf(const Clip& c, const Sample& sound, double projectBpm) {
    std::vector<Hit> out;
    const int window = int(sound.sampleRate * 0.04f);
    for (const double at : warp::onsets(sound)) {
        const auto place = warp::placesOf(c, { at }, projectBpm);
        if (place.empty()) continue;        // not in the part that is heard
        const int from = std::clamp(int(at * sound.sampleRate), 0, sound.frames()), to = std::min(sound.frames(), from + window);
        float peak = 0;
        for (int i = from; i < to; ++i) peak = std::max({ peak, std::abs(sound.left[size_t(i)]), std::abs(sound.right[size_t(i)]) });
        // As a velocity would be: a hit twice as strong does not sound twice as loud
        out.push_back({ place[0], std::sqrt(peak) });
    }
    return out;
}

std::vector<Hit> hitsOf(const Project& p, int track, int from, int to) {
    std::vector<Hit> out;
    for (const Note& n : arranging::songNotes(p, track)) if (n.start >= from && n.start < to) out.push_back({ double(n.start), n.velocity });
    return out;
}

void apply(Pattern& pat, int at, const Feel& feel, float timing, float accents) {
    if (!feel.steps()) return;
    for (Note& n : pat.notes) {
        const int off = steps::offsetOf(n), step = (at + n.start - off) / TICKS_PER_STEP;
        const size_t s = size_t(((step % feel.steps()) + feel.steps()) % feel.steps());
        steps::setOffset(n, int(std::lround(feel.late[s] * timing + float(off) * (1 - timing))));
        n.velocity = std::clamp(n.velocity * (1 + (feel.loud[s] - 1) * accents), 0.05f, 1.f);
    }
    pat.swing *= 1 - timing;        // the feel takes its place
}

std::vector<Feel> load(const QString& path) {
    std::vector<Feel> out;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return out;
    for (const QJsonValue v : QJsonDocument::fromJson(f.readAll()).array()) {
        const QJsonObject o = v.toObject();
        Feel one { o["name"].toString(), {}, {} };
        for (const QJsonValue x : o["late"].toArray()) one.late.push_back(std::clamp(float(x.toDouble()), -MOST, MOST));
        for (const QJsonValue x : o["loud"].toArray()) one.loud.push_back(std::clamp(float(x.toDouble(1)), 0.f, 2.f));
        if (!one.name.isEmpty() && !one.late.empty() && one.late.size() <= 64 && one.late.size() == one.loud.size()) out.push_back(std::move(one));
    }
    return out;
}

bool save(const QString& path, const std::vector<Feel>& feels) {
    QJsonArray list;
    for (const Feel& f : feels) {
        QJsonArray late, loud;
        for (const float x : f.late) late.append(std::round(x * 100) / 100.0);
        for (const float x : f.loud) loud.append(std::round(x * 100) / 100.0);
        list.append(QJsonObject { { "name", f.name }, { "late", late }, { "loud", loud } });
    }
    QSaveFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(QJsonDocument(list).toJson()) >= 0 && f.commit();
}

} // namespace halfstar::feel
