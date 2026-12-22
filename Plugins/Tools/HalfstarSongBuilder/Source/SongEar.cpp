#include "SongEar.h"
#include "audio/Sample.h"
#include "core/Beats.h"
#include "halfstar/kit/Dsp.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace halfstar::songform {

namespace {

// What is heard in a moment, from the bass to the treble: how loud it is, and how much begins there. A
// kick begins, a bass lasts
constexpr size_t BANDS = 5, WHATS = 2 * BANDS;
enum Band { Bass, Warm, Middle, Clear, Treble };
using Heard = std::array<double, WHATS>;        // the levels, then what begins

constexpr double FRAME = 0.01;      // seconds

std::vector<Heard> frames(const Sample& s) {
    const float rate = s.sampleRate;
    const int hop = std::max(16, int(std::lround(rate * FRAME))), count = s.frames() / hop;
    std::vector<Heard> out(size_t(std::max(0, count)), Heard {});
    static constexpr float FROM[] = { 0, 220, 700, 2000, 6500 }, TO[] = { 130, 700, 2000, 5000, 0 };
    std::array<dsp::Biquad, BANDS> under, over;
    for (size_t b = 0; b < BANDS; ++b) {
        if (TO[b] > 0) under[b].set(dsp::Biquad::LowPass, rate, std::min(TO[b], rate * 0.45f), 0.707f);
        if (FROM[b] > 0) over[b].set(dsp::Biquad::HighPass, rate, std::min(FROM[b], rate * 0.4f), 0.707f);
    }
    for (int i = 0; i < count; ++i) {
        std::array<double, BANDS> sum {};
        for (int k = i * hop; k < (i + 1) * hop; ++k) {
            const float x = 0.5f * (s.left[size_t(k)] + s.right[size_t(k)]);
            for (size_t b = 0; b < BANDS; ++b) {
                float y = x;
                if (TO[b] > 0) y = under[b].process(y);
                if (FROM[b] > 0) y = over[b].process(y);
                sum[b] += double(y) * double(y);
            }
        }
        for (size_t b = 0; b < BANDS; ++b) {
            out[size_t(i)][b] = std::sqrt(sum[b] / hop);
            // Against two frames before: a hit is there at once
            out[size_t(i)][b + BANDS] = i < 2 ? 0 : std::max(0.0, out[size_t(i)][b] - 1.3 * out[size_t(i) - 2][b]);
        }
    }
    return out;
}

double apart(const Heard& a, const Heard& b) {
    double sum = 0;
    for (size_t k = 0; k < WHATS; ++k) sum += std::abs(a[k] - b[k]);
    return sum / double(WHATS);
}

// An intro or an ending where nothing is hit, a long chord for example, has no beat of its own: that of the
// rest goes on as long as something is heard
void goOn(std::vector<beats::Beat>& beats, const std::vector<Heard>& fine) {
    if (beats.size() < 9) return;
    double most = 0;
    std::vector<double> loud;
    for (const Heard& h : fine) { double sum = 0; for (size_t b = 0; b < BANDS; ++b) sum += h[b]; loud.push_back(sum); most = std::max(most, sum); }
    size_t from = 0, to = fine.size();
    while (from < to && loud[from] < 0.01 * most) ++from;
    while (to > from && loud[to - 1] < 0.01 * most) --to;
    const double begin = double(from) * FRAME, end = double(to) * FRAME;
    const double before = (beats[8].at - beats[0].at) / 8, after = (beats.back().at - beats[beats.size() - 9].at) / 8;
    if (before < 0.2 || after < 0.2) return;
    std::vector<beats::Beat> intro;
    for (double at = beats.front().at - before; at > begin - 0.1 * before; at -= before) intro.push_back({ std::max(0.0, at), 0, 0 });
    beats.insert(beats.begin(), intro.rbegin(), intro.rend());
    for (double at = beats.back().at + after; at < end + 0.1 * after; at += after) beats.push_back({ at, 0, 0 });
}

} // namespace

Form listen(const Sample& s, double bpm, int beatsInBar) {
    Form out { QStringLiteral("heard"), {}, {}, {} };
    auto beats = beats::find(s, bpm);
    const auto fine = frames(s);
    goOn(beats, fine);
    const int phrase = 4 * beatsInBar;
    if (int(beats.size()) < 2 * phrase) return out;

    // Beat after beat, in decibels under what is usual where the song is full
    std::vector<Heard> each;
    {
        for (size_t b = 0; b + 1 < beats.size(); ++b) {
            const size_t from = std::min(fine.size(), size_t(beats[b].at / FRAME)), to = std::min(fine.size(), size_t(beats[b + 1].at / FRAME));
            Heard h {};
            for (size_t i = from; i < to; ++i) for (size_t k = 0; k < WHATS; ++k) h[k] += fine[i][k] / double(to - from);
            each.push_back(h);
        }
    }
    const int count = int(each.size());
    Heard full {};
    for (size_t k = 0; k < WHATS; ++k) {
        std::vector<double> all;
        for (const Heard& h : each) all.push_back(h[k]);
        std::nth_element(all.begin(), all.begin() + std::ptrdiff_t(all.size() * 4 / 5), all.end());
        // What hardly begins, in a sound that lasts, is not a hit
        full[k] = std::max(k < BANDS ? 1e-5 : 0.08 * full[k - BANDS], all[all.size() * 4 / 5]);
    }
    const auto between = [&](int from, int to) {
        from = std::max(0, from);
        to = std::min(count, to);
        Heard h {};
        for (int i = from; i < to; ++i) for (size_t k = 0; k < WHATS; ++k) h[k] += each[size_t(i)][k] / (to - from);
        for (size_t k = 0; k < WHATS; ++k) h[k] = std::clamp(20 * std::log10(h[k] / full[k] + 1e-6), -24.0, 6.0);
        return h;
    };

    // Music changes every four bars or so: on which beat do most of the changes fall?
    const int down = beats::firstOfBar(beats, beatsInBar);
    int first = 0;
    double most = -1;
    for (int p = 0; p < phrase; ++p) {
        double sum = 0;
        for (int at = p; at < count; at += phrase) if (at >= beatsInBar && at + beatsInBar <= count) { const double d = apart(between(at - phrase, at), between(at, at + phrase)); sum += d * d; }
        if (p % beatsInBar == down) sum *= 1.15;
        if (sum > most) { most = sum; first = p; }
    }

    // Four bars after four bars, and those that sound alike are the same part. A loop is the same each time, a
    // band never is: how much of a change counts depends on the song
    struct Block { int from, to; Heard heard; };
    std::vector<Block> all, blocks;
    for (int at = first ? first - phrase : 0; at < count; at += phrase) {
        const int from = std::max(0, at), to = std::min(at + phrase, count);
        if (to - from >= 2 * beatsInBar - 1) all.push_back({ from, to, between(from, to) });       // or else a few beats before the song, or its last chord
    }
    if (all.empty()) return out;
    std::vector<double> changes;
    for (size_t i = 1; i < all.size(); ++i) changes.push_back(apart(all[i - 1].heard, all[i].heard));
    std::sort(changes.begin(), changes.end());
    const double change = changes.empty() ? 1 : std::clamp(2.5 * changes[changes.size() / 3], 0.5, 2.2);
    for (const Block& b : all) {
        if (blocks.empty() || apart(blocks.back().heard, b.heard) >= change) { blocks.push_back(b); continue; }
        blocks.back().to = b.to;
        blocks.back().heard = between(blocks.back().from, b.to);
    }

    // The fullest parts are the choruses
    const auto force = [](const Heard& h) { double sum = 0; for (const double v : h) sum += v; return sum / double(WHATS); };
    double top = -100;
    for (const Block& b : blocks) top = std::max(top, force(b.heard));
    const auto isChorus = [&](size_t i) { return blocks.size() > 1 && force(blocks[i].heard) >= top - 0.5 * change; };
    bool begun = false;         // the drums or the bass came in
    for (size_t i = 0; i < blocks.size(); ++i) {
        const Heard& h = blocks[i].heard;
        const auto level = [&](Band b) { return h[b] > -9; };
        const auto hits = [&](Band b) { return h[b + BANDS] > -9; };
        Section now;
        now.bars = std::clamp(int(std::lround(double(blocks[i].to - blocks[i].from) / beatsInBar)), 1, 64);
        const bool kick = hits(Bass), bass = level(Bass), snare = hits(Clear), hats = hits(Treble);
        const bool drums = int(kick) + int(snare) + int(hats) >= 2, bare = !drums && !bass;
        const bool chorus = isChorus(i), leads = i + 1 < blocks.size() && isChorus(i + 1);
        if (chorus) now.name = QStringLiteral("Chorus");
        else if (i == 0 || (bare && !begun)) now.name = QStringLiteral("Intro");
        else if (i + 1 == blocks.size()) now.name = QStringLiteral("Outro");
        else if (leads && now.bars <= 8 && out.sections.back().name != QLatin1String("Chorus")) now.name = QStringLiteral("Pre-chorus");
        else now.name = bare ? QStringLiteral("Bridge") : QStringLiteral("Verse");
        begun |= !bare;
        if (chorus) {
            now.parts = QStringLiteral("*");
            now.breath = i > 0;
        } else {
            now.parts = QStringLiteral("C");
            for (const auto& [plays, letters] : { std::pair(kick, "K"), std::pair(snare, "S"), std::pair(hats, "H"), std::pair(drums, "D"), std::pair(bass, "B"),
                                                  std::pair(now.name == QLatin1String("Intro") || now.name == QLatin1String("Outro"), "l"), std::pair(now.name == QLatin1String("Verse") || now.name == QLatin1String("Pre-chorus"), "V"), std::pair(now.name == QLatin1String("Bridge"), "VL") })
                if (plays) now.parts += QLatin1String(letters);
        }
        Section* last = out.sections.empty() ? nullptr : &out.sections.back();
        if (last && chorus && last->name == now.name && last->bars + now.bars <= 32) { last->bars += now.bars; continue; }
        // Four bars, then four more with something else before a chorus: they lead to it together
        const auto has = [](const QString& parts, QChar c) { return c == QLatin1Char('V') || c == QLatin1Char('L') || parts.contains(c); };
        const auto more = [&] { return std::all_of(last->parts.begin(), last->parts.end(), [&](QChar c) { return has(now.parts, c); }); };
        const bool climbs = last && now.name == QLatin1String("Pre-chorus") && last->bars == 4 && now.bars == 4 && (last->name == QLatin1String("Bridge") || last->name == QLatin1String("Verse"));
        // Twice the same part, with more in the second half: that comes in halfway
        if (last && !chorus && last->bars == now.bars && (climbs || last->name == now.name) && more()) {
            if (climbs && last->name == QLatin1String("Verse")) last->name = now.name;
            for (const QChar c : now.parts) if (!last->parts.contains(c) && !last->parts.contains(c.toUpper())) last->parts += c.toLower();
            last->bars *= 2;
            continue;
        }
        out.sections.push_back(std::move(now));
    }
    return out;
}

} // namespace halfstar::songform
