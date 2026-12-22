#include "Modulation.h"
#include "Automation.h"

#include <algorithm>
#include <cmath>

namespace halfstar::modulation {

QString macroParam(int macro) { return QStringLiteral("macro/0/%1").arg(macro); }
QString lfoParam(int id, int index) { return QStringLiteral("lfo/0/%1/%2").arg(id).arg(index); }

int macroOf(const QString& id) {
    if (!id.startsWith(QLatin1String("macro/"))) return -1;
    const int n = id.section(QLatin1Char('/'), 2, 2).toInt();
    return n >= 0 && n < MACRO_COUNT ? n : -1;
}

// ---------------------------------------------------------------------------
// LFO
// ---------------------------------------------------------------------------
struct Rate { const char* name; double beats; };
static constexpr Rate kRates[] = {      // stored by position: only add at the end
    { "8 bars", 32 }, { "4 bars", 16 }, { "2 bars", 8 }, { "1 bar", 4 }, { "1/2", 2 }, { "1/4", 1 }, { "1/8", 0.5 }, { "1/16", 0.25 },
    { "1/2 dotted", 3 }, { "1/4 dotted", 1.5 }, { "1/8 dotted", 0.75 }, { "1/2 triplet", 4.0 / 3 }, { "1/4 triplet", 2.0 / 3 }, { "1/8 triplet", 1.0 / 3 },
};

double cycleTicks(int rate) { return kRates[std::clamp(rate, 0, int(std::size(kRates)) - 1)].beats * PPQ; }

const std::vector<ParamInfo>& lfoParams() {
    static const std::vector<ParamInfo> infos = [] {
        const QString group = QStringLiteral("LFO");
        std::vector<ParamInfo> l(LfoP::Count);
        QStringList rates;
        for (const Rate& r : kRates) rates << QString::fromLatin1(r.name);
        const QStringList shapes { "Sine", "Triangle", "Ramp up", "Ramp down", "Square", "Random steps", "Random curve", "Drawn by hand" };
        l[LfoP::Shape] = { QStringLiteral("Shape"), 0, float(shapes.size() - 1), 0, ParamKind::Choice, {}, shapes, group };
        l[LfoP::Rate] = { QStringLiteral("Rate"), 0, float(rates.size() - 1), 3, ParamKind::Choice, {}, rates, group };
        l[LfoP::Depth] = { QStringLiteral("Depth"), -1, 1, 0.3f, ParamKind::Linear, QStringLiteral("%"), {}, group };
        l[LfoP::Phase] = { QStringLiteral("Phase"), 0, 1, 0, ParamKind::Linear, QStringLiteral("%"), {}, group };
        const QStringList ways { "Both ways", "Up only", "Down only" };
        l[LfoP::Way] = { QStringLiteral("Direction"), 0, float(ways.size() - 1), 0, ParamKind::Choice, {}, ways, group };
        return l;
    }();
    return infos;
}

const std::vector<ParamInfo>& macroParams() {
    static const std::vector<ParamInfo> infos { { QStringLiteral("Macro"), 0, 1, 0, ParamKind::Linear, QStringLiteral("%"), {}, QStringLiteral("Macros") } };
    return infos;
}

// The same number for the same cycle of the same LFO: an export sounds like what was heard
static float randomAt(int id, long long cycle) {
    unsigned long long x = (static_cast<unsigned long long>(cycle) + 1) * 0x9E3779B97F4A7C15ull ^ (static_cast<unsigned long long>(id) << 32);
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
    x ^= x >> 31;
    return float(double(x >> 11) / double(1ull << 53)) * 2.f - 1.f;
}

float lfoValue(const Lfo& lfo, double tick) {
    if (lfo.values.size() < LfoP::Count) return 0.f;
    const double turns = tick / cycleTicks(int(lfo.values[LfoP::Rate])) + lfo.values[LfoP::Phase];
    const double cycle = std::floor(turns);
    const float t = float(turns - cycle);
    switch (LfoShape(int(lfo.values[LfoP::Shape]))) {
    case LfoShape::Triangle: return t < 0.25f ? 4 * t : t < 0.75f ? 2 - 4 * t : 4 * t - 4;
    case LfoShape::RampUp: return 2 * t - 1;
    case LfoShape::RampDown: return 1 - 2 * t;
    case LfoShape::Square: return t < 0.5f ? 1.f : -1.f;
    case LfoShape::Random: return randomAt(lfo.id, static_cast<long long>(cycle));
    case LfoShape::Drift: {
        const float from = randomAt(lfo.id, static_cast<long long>(cycle)), to = randomAt(lfo.id, static_cast<long long>(cycle) + 1);
        return from + (to - from) * t * t * (3 - 2 * t);
    }
    case LfoShape::Drawn: return lfo.points.empty() ? 0.f : 2 * automation::valueAt(lfo.points, double(t) * Lfo::SPAN) - 1;
    default: return float(std::sin(2 * M_PI * t));
    }
}

float lfoOffset(const Lfo& lfo, double tick) {
    if (lfo.values.size() < LfoP::Count) return 0.f;
    const float v = 0.5f * lfoValue(lfo, tick), depth = lfo.values[LfoP::Depth];
    switch (LfoWay(int(lfo.values[LfoP::Way]))) {
    case LfoWay::Up: return depth * (v + 0.5f);
    case LfoWay::Down: return depth * (v - 0.5f);
    default: return depth * v;      // half of the range each way
    }
}

// ---------------------------------------------------------------------------
// Shapes drawn by hand
// ---------------------------------------------------------------------------
std::vector<AutoPoint> pointsOf(LfoShape shape) {
    constexpr int S = Lfo::SPAN;
    switch (shape) {
    case LfoShape::Sine: return { { 0, 0.5f, -0.3f }, { S / 4, 1.f, 0.3f }, { S / 2, 0.5f, -0.3f }, { S * 3 / 4, 0.f, 0.3f }, { S, 0.5f } };
    case LfoShape::RampUp: return { { 0, 0.f }, { S, 1.f } };
    case LfoShape::RampDown: return { { 0, 1.f }, { S, 0.f } };
    case LfoShape::Square: return { { 0, 1.f, 0.f, true }, { S / 2, 0.f, 0.f, true }, { S, 0.f } };
    default: return { { 0, 0.5f }, { S / 4, 1.f }, { S * 3 / 4, 0.f }, { S, 0.5f } };
    }
}

// One character per step, from 0 to 9
static std::vector<AutoPoint> steps(const char* levels) {
    std::vector<AutoPoint> out;
    const int n = int(std::char_traits<char>::length(levels));
    for (int i = 0; i < n; ++i) out.push_back({ Lfo::SPAN * i / n, float(levels[i] - '0') / 9.f, 0.f, true });
    out.push_back({ Lfo::SPAN, out.back().value });
    return out;
}

const std::vector<DrawnShape>& drawnShapes() {
    constexpr int S = Lfo::SPAN;
    static const std::vector<DrawnShape> list {
        { QStringLiteral("Pump"), { { 0, 0.f, -0.35f }, { S * 3 / 4, 1.f }, { S, 1.f } } },
        { QStringLiteral("Slow pump"), { { 0, 0.f, 0.35f }, { S, 1.f } } },
        { QStringLiteral("Swell"), { { 0, 0.f, 0.5f }, { S * 7 / 8, 1.f }, { S, 0.f } } },
        { QStringLiteral("Pluck"), { { 0, 1.f, -0.6f }, { S, 0.f } } },
        { QStringLiteral("Gate"), steps("90909090") },
        { QStringLiteral("Trance gate"), steps("9099090990990909") },
        { QStringLiteral("Stairs up"), steps("02468") },
        { QStringLiteral("Stairs down"), steps("97531") },
        { QStringLiteral("Zigzag"), { { 0, 0.f }, { S / 4, 1.f }, { S / 2, 0.3f }, { S * 3 / 4, 0.8f }, { S, 0.f } } },
    };
    return list;
}

void tidyPoints(std::vector<AutoPoint>& points) {
    if (points.empty()) return;
    for (auto& p : points) { p.tick = std::clamp(p.tick, 0, Lfo::SPAN); p.value = std::clamp(p.value, 0.f, 1.f); }
    std::stable_sort(points.begin(), points.end(), [](const AutoPoint& a, const AutoPoint& b) { return a.tick < b.tick; });
    if (points.front().tick != 0) points.insert(points.begin(), { 0, points.front().value });
    if (points.back().tick != Lfo::SPAN) points.push_back({ Lfo::SPAN, points.back().value });
}

// ---------------------------------------------------------------------------
// Edits
// ---------------------------------------------------------------------------
static float targetNorm(const MacroTarget& t, float macro) { return t.from + (t.to - t.from) * macro; }

void setValue(Project& p, const QString& id, float value) {
    const ParamRef ref = resolveParam(p, id);
    if (!ref.valid()) return;
    if (id.startsWith(QLatin1String("lfo/")) && int(value) == int(LfoShape::Drawn) && id.endsWith(QStringLiteral("/%1").arg(int(LfoP::Shape)))) {
        // The drawing starts from the shape that was there
        const int lfo = id.section(QLatin1Char('/'), 2, 2).toInt();
        for (Lfo& l : p.lfos) if (l.id == lfo && l.points.empty()) l.points = pointsOf(LfoShape(int(l.values[LfoP::Shape])));
    }
    *ref.value = value;
    if (const int n = macroOf(id); n >= 0)
        for (const auto& t : p.macros[size_t(n)].targets) resolveParam(p, t.param).setNorm(targetNorm(t, value));
}

bool canLink(const QString& id) { return !id.isEmpty() && macroOf(id) < 0; }
bool canMove(const QString& id) { return !id.isEmpty() && !id.startsWith(QLatin1String("lfo/")); }

bool link(Project& p, int n, const QString& id) {
    const ParamRef ref = resolveParam(p, id);
    if (n < 0 || n >= MACRO_COUNT || !ref.valid() || !canLink(id)) return false;
    // A setting follows one macro at a time: two would fight over it
    for (int i = 0; i < MACRO_COUNT; ++i) unlink(p, i, id);
    Macro& m = p.macros[size_t(n)];
    MacroTarget t { id };
    const float now = ref.norm(), at = m.value;
    if (m.targets.empty()) {
        m.value = now;
    } else {
        const float slope = std::min(at > 0 ? now / at : 1.f, at < 1 ? (1 - now) / (1 - at) : 1.f);
        if (slope >= 0.25f) { t.from = std::clamp(now - slope * at, 0.f, 1.f); t.to = std::clamp(now + slope * (1 - at), 0.f, 1.f); }
    }
    m.targets.push_back(t);
    return true;
}

void unlink(Project& p, int n, const QString& id) {
    if (n >= 0 && n < MACRO_COUNT) std::erase_if(p.macros[size_t(n)].targets, [&](const MacroTarget& t) { return t.param == id; });
}

int addLfo(Project& p, const QString& id) {
    if (!canMove(id) || !resolveParam(p, id).valid()) return 0;
    Lfo l;
    l.id = p.newId();
    l.param = id;
    l.values = defaultValues(lfoParams());
    p.lfos.push_back(l);
    return l.id;
}

void removeLfo(Project& p, int id) {
    std::erase_if(p.lfos, [id](const Lfo& l) { return l.id == id; });
    p.pruneLinks();
}

void copyLinks(Project& p, const QString& from, const QString& to) {
    for (size_t i = 0, n = p.lfos.size(); i < n; ++i) {
        if (!p.lfos[i].param.startsWith(from)) continue;
        Lfo copy = p.lfos[i];
        copy.id = p.newId();
        copy.param = to + copy.param.mid(from.size());
        p.lfos.push_back(copy);
    }
    for (Macro& m : p.macros)
        for (size_t i = 0, n = m.targets.size(); i < n; ++i) {
            if (!m.targets[i].param.startsWith(from)) continue;
            MacroTarget copy = m.targets[i];
            copy.param = to + copy.param.mid(from.size());
            m.targets.push_back(copy);
        }
}

// ---------------------------------------------------------------------------
// While the song plays
// ---------------------------------------------------------------------------
void apply(Project& p, const Entry& entry) {
    const auto move = [&](bool macros) {
        for (const Lfo& l : p.lfos) {
            if (!l.on || p.heldParams.contains(l.param) || (macroOf(l.param) >= 0) != macros || l.values.size() < LfoP::Count) continue;
            const int i = entry(l.param);
            if (i < 0) continue;
            const ParamRef ref = resolveParam(p, l.param);
            ref.setNorm(std::clamp(ref.norm() + lfoOffset(l, p.automated[size_t(i)].tick), 0.f, 1.f));
        }
    };
    move(true);
    // Macros that move by themselves take their settings along, except those that have a curve
    for (int n = 0; n < MACRO_COUNT; ++n) {
        const Macro& m = p.macros[size_t(n)];
        if (m.targets.empty()) continue;
        const QString id = macroParam(n);
        const bool moving = std::any_of(p.lfos.begin(), p.lfos.end(), [&](const Lfo& l) { return l.on && l.param == id; }) ||
                            std::any_of(p.automated.begin(), p.automated.end(), [&](const Project::Automated& a) { return a.param == id && (a.clip >= 0 || a.before >= 0); });
        if (!moving) continue;
        for (const auto& t : m.targets) {
            const int i = entry(t.param);
            if (i < 0 || p.heldParams.contains(t.param) || p.automated[size_t(i)].clip >= 0 || p.automated[size_t(i)].before >= 0) continue;
            resolveParam(p, t.param).setNorm(targetNorm(t, m.value));
        }
    }
    move(false);
}

} // namespace halfstar::modulation
