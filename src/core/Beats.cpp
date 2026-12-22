#include "Beats.h"
#include "Warp.h"
#include "audio/Sample.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>

namespace halfstar::beats {

namespace {

constexpr double FRAME = 0.01;      // seconds

// What begins, in every frame: the rise of the loudness in six parts of the spectrum
struct Begins { double most = 0; std::vector<float> all, low; std::array<std::vector<float>, 6> bands; };

Begins begins(const Sample& s) {
    const double rate = s.sampleRate;
    const int hop = std::max(16, int(std::lround(rate * FRAME))), count = s.frames() / hop;
    Begins out;
    out.all.assign(size_t(std::max(0, count)), 0.f);
    out.low = out.all;
    out.bands.fill(out.all);
    // Low-pass filters one above the other: a band is what one lets through and the one below does not
    constexpr std::array<double, 6> tops { 120, 300, 800, 2200, 6000, 14000 };
    std::array<double, 6> a {};
    for (size_t b = 0; b < tops.size(); ++b) a[b] = 1 - std::exp(-2 * 3.14159265358979 * std::min(tops[b], rate * 0.45) / rate);
    std::array<std::array<double, 2>, 6> z {};
    std::array<double, 6> before {};
    before.fill(-1);
    for (int i = 0; i < count; ++i) {
        std::array<double, 6> sum {};
        for (int k = i * hop; k < (i + 1) * hop; ++k) {
            const double x = 0.5 * (double(s.left[size_t(k)]) + double(s.right[size_t(k)]));
            double under = 0;
            for (size_t b = 0; b < tops.size(); ++b) {
                z[b][0] += a[b] * (x - z[b][0]);
                z[b][1] += a[b] * (z[b][0] - z[b][1]);
                const double band = z[b][1] - under;
                under = z[b][1];
                sum[b] += band * band;
            }
        }
        for (size_t b = 0; b < tops.size(); ++b) {
            const double loud = std::log(1 + 1000 * std::sqrt(sum[b] / hop));
            const float rise = before[b] < 0 ? 0.f : float(std::max(0.0, loud - before[b]));
            out.bands[b][size_t(i)] = rise;
            if (b == 0) out.low[size_t(i)] = rise;
            before[b] = loud;
        }
    }
    // Each part counts for what it has of its own, the bass the most: the beat is there more often than
    // in the cymbals. Against what is around: a quiet verse has beats too
    constexpr std::array<float, 6> weight { 1.f, 1.f, 1.f, 1.f, 0.5f, 0.5f };
    const int nearby = int(0.5 / FRAME);
    std::vector<double> total(size_t(std::max(0, count)) + 1, 0.0);
    double power = 0;
    for (size_t b = 0; b < tops.size(); ++b) {
        double own = 0;
        for (const float v : out.bands[b]) own += double(v) * double(v);
        out.most = std::max(out.most, std::sqrt(own / std::max(1, count)));
        const float usual = float(std::sqrt(own / std::max(1, count)) + 0.05);
        // That something begins matters more than how loud it is
        for (int i = 0; i < count; ++i) out.all[size_t(i)] += weight[b] * out.bands[b][size_t(i)] / (out.bands[b][size_t(i)] + usual);
    }
    for (size_t i = 0; i < out.all.size(); ++i) total[i + 1] = total[i] + double(out.all[i]);
    for (int i = 0; i < count; ++i) {
        const int from = std::max(0, i - nearby), to = std::min(count, i + nearby);
        out.all[size_t(i)] = std::max(0.f, out.all[size_t(i)] - float((total[size_t(to)] - total[size_t(from)]) / (to - from)));
        power += double(out.all[size_t(i)]) * double(out.all[size_t(i)]);
    }
    const float scale = power > 0 ? float(1 / std::sqrt(power / count)) : 0.f;
    for (float& v : out.all) v *= scale;
    return out;
}

// The time between two beats, in frames, second after second: a player slows down and speeds up, but
// does not jump. sure: how much the sound repeats itself at that pace, 0 for a noise
std::vector<double> periods(const Begins& begins, double around, double* sure) {
    constexpr int CHOICES = 112, REACH = 7;      // seconds, on each side
    const double shortest = 60 / 210.0 / FRAME, longest = 60 / 45.0 / FRAME;
    std::array<double, CHOICES> period {}, taste {};
    for (int c = 0; c < CHOICES; ++c) {
        period[size_t(c)] = shortest * std::pow(longest / shortest, double(c) / (CHOICES - 1));
        const double octaves = std::log2(60 / (period[size_t(c)] * FRAME) / around);
        taste[size_t(c)] = std::exp(-0.5 * octaves * octaves / (0.8 * 0.8));
    }
    // A little blurred: nobody comes back to the hundredth of a second. Every part of the spectrum on
    // its own, as the bass and the cymbals each have their pattern
    const int count = int(begins.all.size()), second = int(1 / FRAME), steps = count / second + 1;
    std::vector<std::vector<float>> parts;
    for (const auto& band : begins.bands) {
        std::vector<float> v(band.size(), 0.f);
        constexpr float shape[] = { 1.f, 0.85f, 0.5f, 0.2f };
        for (int i = 0; i < count; ++i) for (int k = -3; k <= 3; ++k) if (i + k >= 0 && i + k < count) v[size_t(i)] += band[size_t(i + k)] * shape[std::abs(k)];
        parts.push_back(std::move(v));
    }
    const int lags = std::min(int(longest * 8) + 2, (2 * REACH - 2) * second);
    std::vector<std::array<float, CHOICES>> score(static_cast<size_t>(steps)), clear(static_cast<size_t>(steps));
    std::vector<std::array<int, CHOICES>> from(static_cast<size_t>(steps));
    std::vector<double> alike(static_cast<size_t>(lags));
    for (int s = 0; s < steps; ++s) {
        const int lo = std::max(0, (s - REACH) * second), hi = std::min(count, (s + REACH) * second);
        std::fill(alike.begin(), alike.end(), 0.0);
        double weights = 1e-9;
        for (const auto& v : parts) {
            double mean = 0, power = 0;
            for (int i = lo; i < hi; ++i) mean += double(v[size_t(i)]) / std::max(1, hi - lo);
            for (int i = lo; i < hi; ++i) power += (double(v[size_t(i)]) - mean) * (double(v[size_t(i)]) - mean);
            if (power < 1e-3) continue;
            weights += 1;
            for (int lag = 1; lag < lags && lag < hi - lo - second; ++lag) {
                double sum = 0;
                for (int i = lo; i + lag < hi; ++i) sum += (double(v[size_t(i)]) - mean) * (double(v[size_t(i + lag)]) - mean);
                alike[size_t(lag)] += sum / power * (hi - lo) / (hi - lo - lag);
            }
        }
        const auto at = [&](double lag) {
            const size_t whole = size_t(lag);
            if (whole + 1 >= alike.size()) return 0.0;
            return ((1 - (lag - double(whole))) * alike[whole] + (lag - double(whole)) * alike[whole + 1]) / weights;
        };
        for (int c = 0; c < CHOICES; ++c) {
            // Music comes back after a beat, two, four and eight, and has smaller steps between
            const double p = period[size_t(c)];
            const double heard = 0.5 * at(p) + 0.5 * at(2 * p) + 1.0 * at(4 * p) + 0.5 * at(8 * p) + 0.5 * at(p / 2) + 0.5 * at(p / 4);
            clear[size_t(s)][size_t(c)] = float(heard);
            double best = -1e18;
            int which = c;
            if (s == 0) best = 0;
            else for (int k = std::max(0, c - 8); k <= std::min(CHOICES - 1, c + 8); ++k)
                if (const double v = double(score[size_t(s - 1)][size_t(k)]) - 0.02 * (c - k) * (c - k); v > best) { best = v; which = k; }
            score[size_t(s)][size_t(c)] = float(best + heard * taste[size_t(c)]);
            from[size_t(s)][size_t(c)] = which;
        }
    }
    std::vector<double> out(static_cast<size_t>(steps));
    int c = int(std::max_element(score.back().begin(), score.back().end()) - score.back().begin());
    *sure = 0;
    for (int s = steps - 1; s >= 0; --s) { out[size_t(s)] = period[size_t(c)]; *sure += double(clear[size_t(s)][size_t(c)]) / steps; c = from[size_t(s)][size_t(c)]; }
    return out;
}

} // namespace

std::vector<Beat> find(const Sample& s, double around) {
    const Begins b = begins(s);
    const int count = int(b.all.size());
    if (count < int(3 / FRAME) || b.most < 0.05) return {};       // too short, or nothing begins: a held note
    double sure = 0;
    const std::vector<double> pace = periods(b, around, &sure);
    if (sure < 0.3) return {};      // a noise, someone who speaks, a cloud of notes
    // The row of moments with the most that begins on them, and the steadiest: each one looks for the
    // best one before it
    std::vector<float> score(size_t(count), 0.f);
    std::vector<int> back(size_t(count), -1);
    for (int i = 0; i < count; ++i) {
        const double at = i * FRAME, period = pace[size_t(at)] + (at - std::floor(at)) * (pace[std::min(pace.size() - 1, size_t(at) + 1)] - pace[size_t(at)]);
        float best = 0;     // it may be the first
        for (int k = i - int(period * 1.8); k <= i - int(period * 0.55); ++k) {
            if (k < 0) continue;
            const double off = std::log((i - k) / period);
            if (const float v = score[size_t(k)] - float(250 * off * off); v > best) { best = v; back[size_t(i)] = k; }
        }
        score[size_t(i)] = best + b.all[size_t(i)];
    }
    int last = count - 1;
    for (int i = std::max(0, count - int(pace.back() * 1.5)); i < count; ++i) if (score[size_t(i)] > score[size_t(last)]) last = i;
    std::vector<Beat> out;
    const auto around3 = [&](const std::vector<float>& v, int i) { float m = 0; for (int k = std::max(0, i - 2); k <= std::min(count - 1, i + 2); ++k) m = std::max(m, v[size_t(k)]); return m; };
    for (int i = last; i >= 0; i = back[size_t(i)]) out.push_back({ i * FRAME, around3(b.low, i), around3(b.all, i) });
    std::reverse(out.begin(), out.end());
    // Nothing is played before the first sound, nor after the last
    const auto heard = [](const Beat& x) { return x.strength > 0.5f; };
    while (!out.empty() && !heard(out.front())) out.erase(out.begin());
    while (!out.empty() && !heard(out.back())) out.pop_back();
    // A regular beat: most of them have something that begins, much more than elsewhere
    if (out.size() < 6 || std::count_if(out.begin(), out.end(), heard) < std::ptrdiff_t(out.size()) / 2) return {};
    // Before the drums come in, and after they leave, the beat goes on at the pace that it has with them
    std::vector<float> usual;
    for (const Beat& x : out) usual.push_back(x.strength);
    std::nth_element(usual.begin(), usual.begin() + std::ptrdiff_t(usual.size() * 3 / 4), usual.end());
    const float strong = 0.5f * usual[usual.size() * 3 / 4];
    const auto clear = [&](size_t i, int way) { int n = 0; for (int k = 0; k < 4; ++k) { const auto at = std::ptrdiff_t(i) + k * way; n += at >= 0 && at < std::ptrdiff_t(out.size()) && out[size_t(at)].strength > strong; } return n >= 3; };
    size_t from = 0, to = out.size() - 1;
    while (from + 8 < out.size() && !clear(from, 1)) ++from;
    while (to > from + 8 && !clear(to, -1)) --to;
    if (from >= 4 && from + 8 < out.size()) { const double each = (out[from + 8].at - out[from].at) / 8; for (size_t i = 0; i < from; ++i) out[i].at = out[from].at - double(from - i) * each; }
    if (to + 4 < out.size() && to >= 8) { const double each = (out[to].at - out[to - 8].at) / 8; for (size_t i = to + 1; i < out.size(); ++i) out[i].at = out[to].at + double(i - to) * each; }
    std::erase_if(out, [&](const Beat& x) { return x.at < 0 || x.at > s.seconds(); });
    // Exactly where the hit begins, when there is one
    const std::vector<double> hits = warp::onsets(s);
    for (Beat& x : out) {
        const auto after = std::lower_bound(hits.begin(), hits.end(), x.at);
        double closest = 0.04;
        for (auto it : { after, after == hits.begin() ? after : after - 1 }) if (it != hits.end() && std::abs(*it - x.at) < std::abs(closest)) closest = *it - x.at;
        if (closest != 0.04) x.at += closest;
    }
    return out;
}

std::vector<Beat> every(const std::vector<Beat>& beats, int step, int from) {
    std::vector<Beat> out;
    for (size_t i = size_t(std::max(0, from)); i < beats.size(); i += size_t(std::max(1, step))) out.push_back(beats[i]);
    return out;
}

std::vector<Beat> twice(const std::vector<Beat>& beats) {
    std::vector<Beat> out;
    for (size_t i = 0; i < beats.size(); ++i) {
        out.push_back(beats[i]);
        if (i + 1 < beats.size()) out.push_back({ 0.5 * (beats[i].at + beats[i + 1].at), 0, 0 });
    }
    return out;
}

int firstOfBar(const std::vector<Beat>& beats, int beatsInBar) {
    if (beatsInBar < 2) return 0;
    std::vector<double> sum(size_t(beatsInBar), 0.0), count(size_t(beatsInBar), 0.0);
    double low = 1e-9, all = 1e-9;
    for (const Beat& b : beats) { low += double(b.low); all += double(b.strength); }
    for (size_t i = 0; i < beats.size(); ++i) {
        sum[i % size_t(beatsInBar)] += double(beats[i].low) / low + 0.5 * double(beats[i].strength) / all;
        count[i % size_t(beatsInBar)] += 1;
    }
    for (size_t i = 0; i < sum.size(); ++i) sum[i] /= std::max(1.0, count[i]);
    return int(std::max_element(sum.begin(), sum.end()) - sum.begin());
}

// The part of the sound that is heard, in seconds
static std::pair<double, double> heardPart(const Project& p, const Clip& c) {
    const TempoMap map = p.tempoMap();
    if (c.tempoSync && c.sourceBpm > 1) return { warp::secondsAt(c, c.offset), warp::secondsAt(c, c.offset + c.length) };
    const double zero = c.start - c.offset;
    return { map.secondsBetween(zero, c.start), map.secondsBetween(zero, c.start + c.length) };
}

// The sound as it was recorded, its second 0 at that second of the song
static void put(const TempoMap& map, Clip& c, double zero, const std::pair<double, double>& part) {
    c.tempoSync = false;
    c.warp.clear();
    c.start = std::max(0, int(std::lround(map.tickAt(zero + part.first))));
    c.offset = std::max(0, c.start - int(std::lround(map.tickAt(zero))));        // the same for all that were recorded together
    c.length = std::max(1, int(std::lround(map.tickAt(zero + part.second) - c.start)));
}

int firstNow(const Project& p, const Clip& c, const std::vector<Beat>& beats) {
    if (c.tempoSync || beats.size() < 2) return -1;
    const TempoMap map = p.tempoMap();
    const double zero = map.secondsAt(c.start - c.offset);
    const int bar = p.meter.barTicks();
    int found = -1, bars = 0, on = 0;
    for (size_t i = 0; i < beats.size(); ++i) {
        const double tick = map.tickAt(zero + beats[i].at), off = std::abs(tick / bar - std::round(tick / bar)) * bar;
        if (off > p.meter.pulseTicks() / 2.0) continue;
        ++bars;
        if (off < p.meter.pulseTicks() / 6.0) { ++on; if (found < 0) found = int(i); }
    }
    return bars && on * 3 >= bars * 2 ? found : -1;
}

bool follow(Project& p, int clip, const std::vector<Beat>& beats, int first, const std::vector<int>& together) {
    Clip* c = p.clip(clip);
    if (!c || c->type != ClipType::Audio) return false;
    const int bar = p.meter.barTicks(), pulse = p.meter.pulseTicks(), inBar = std::max(1, bar / pulse);
    const auto part = heardPart(p, *c);
    // Where the others are, against this one
    struct Other { Clip* clip; double zero; std::pair<double, double> part; };
    std::vector<Other> others;
    const TempoMap was = p.tempoMap();
    const double zeroWas = was.secondsAt(c->start) - part.first;
    for (const int id : together) if (Clip* o = p.clip(id); o && id != clip && o->type == ClipType::Audio) { const auto op = heardPart(p, *o); others.push_back({ o, was.secondsAt(o->start) - op.first - zeroWas, op }); }

    std::vector<double> lines;      // where a bar begins, in the sound
    for (size_t i = size_t(((first % inBar) + inBar) % inBar); i < beats.size(); i += size_t(inBar)) if (beats[i].at >= part.first - 0.05 && beats[i].at < part.second) lines.push_back(beats[i].at);
    if (lines.size() < 2) return false;
    const auto bpmOf = [&](double seconds, int bars) { return std::clamp(60.0 * bars * bar / PPQ / std::max(1e-3, seconds), MIN_BPM, MAX_BPM); };
    // The song begins to follow at the bar of the clip; what is played before the first bar line has its tempo
    const double opening = bpmOf(lines[1] - lines[0], 1);
    const int base = c->start / bar * bar;
    const double pickup = std::max(0.0, lines[0] - part.first) * opening / 60 * PPQ;
    const int line = base + int(std::ceil((pickup - 2) / bar)) * bar;
    std::vector<TempoPoint> points;
    points.push_back({ base, opening, false });
    // As long as the same tempo is right to a hundredth of a second, there is nothing to change
    for (size_t i = 0; i + 1 < lines.size();) {
        size_t to = i + 1;
        while (to + 1 < lines.size()) {
            const double each = (lines[to + 1] - lines[i]) / double(to + 1 - i);
            bool right = true;
            for (size_t k = i + 1; k <= to && right; ++k) right = std::abs(lines[i] + double(k - i) * each - lines[k]) < 0.012;
            if (!right) break;
            ++to;
        }
        const TempoPoint point { line + int(i) * bar, bpmOf(lines[to] - lines[i], int(to - i)), false };
        if (points.back().tick == point.tick) points.back() = point; else points.push_back(point);
        i = to;
    }
    const int end = line + int(lines.size()) * bar;
    std::erase_if(p.tempos, [&](const TempoPoint& t) { return t.tick >= base && t.tick < end; });
    if (base == 0) { p.bpm = points.front().bpm; points.erase(points.begin()); }
    p.tempos.insert(p.tempos.end(), points.begin(), points.end());
    std::sort(p.tempos.begin(), p.tempos.end(), [](const TempoPoint& x, const TempoPoint& y) { return x.tick < y.tick; });

    const TempoMap map = p.tempoMap();
    const double zero = map.secondsAt(line) - lines[0];
    put(map, *c, zero, part);
    for (Other& o : others) put(map, *o.clip, zero + o.zero, o.part);
    return true;
}

} // namespace halfstar::beats
