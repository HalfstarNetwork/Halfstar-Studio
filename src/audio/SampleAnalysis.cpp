#include "SampleAnalysis.h"
#include "Fft.h"

#include <QFileInfo>
#include <QRegularExpression>
#include <algorithm>
#include <array>
#include <cmath>

namespace halfstar::analysis {

namespace {

constexpr double kPi = 3.14159265358979;

// Sixty seconds are enough: the middle of longer sounds, where the song plays in full
std::vector<float> mono(const Sample& s, double maxSeconds = 60) {
    const int all = s.frames(), n = std::min(all, int(maxSeconds * s.sampleRate));
    const int from = (all - n) / 2;
    std::vector<float> m(size_t(n), 0.f);
    for (int i = 0; i < n; ++i) m[size_t(i)] = 0.5f * (s.left[size_t(from + i)] + s.right[size_t(from + i)]);
    return m;
}

std::vector<float> hann(int n) {
    std::vector<float> w(size_t(n), 0.f);
    for (int i = 0; i < n; ++i) w[size_t(i)] = float(0.5 - 0.5 * std::cos(2 * kPi * i / n));
    return w;
}

// How much new sound comes in at each moment: hits and note starts stand out
struct Onsets { std::vector<float> value; double perSecond = 0; };

Onsets onsets(const std::vector<float>& x, float sr) {
    constexpr int kSize = 2048, kBands = 24;   // long enough for two waves of a deep bass
    const int hop = std::max(1, int(sr / 200));
    Onsets o;
    o.perSecond = double(sr) / hop;
    const auto window = hann(kSize);
    std::vector<std::complex<float>> a(kSize);
    std::array<int, kBands + 1> edge {};
    for (int b = 0; b <= kBands; ++b) edge[size_t(b)] = std::clamp(int(40.0 * std::pow(300.0, double(b) / kBands) * kSize / sr), 1, kSize / 2);
    std::array<float, kBands> last {};
    bool first = true;
    // The sound is read from half a window before its start, so that a hit on the first sample counts
    for (int at = -kSize / 2; at < int(x.size()); at += hop) {
        for (int i = 0; i < kSize; ++i) {
            const int p = at + i;
            a[size_t(i)] = p >= 0 && p < int(x.size()) ? x[size_t(p)] * window[size_t(i)] : 0.f;
        }
        fft(a);
        float flux = 0;
        for (int b = 0; b < kBands; ++b) {
            float e = 0;
            const int to = std::max(edge[size_t(b)] + 1, edge[size_t(b) + 1]);
            for (int k = edge[size_t(b)]; k < to; ++k) e += std::norm(a[size_t(k)]);
            const float level = std::log1p(100.f * std::sqrt(e) / kSize * 8.f);
            if (!first) flux += std::max(0.f, level - last[size_t(b)]);
            last[size_t(b)] = level;
        }
        first = false;
        o.value.push_back(flux);
    }
    return o;
}

// The same curve without its slow movements, and softened a little: hits played by hand still line up
std::vector<double> sharpened(const Onsets& o) {
    const int n = int(o.value.size()), wide = int(o.perSecond * 0.25);
    std::vector<double> sum(size_t(n) + 1, 0.0), out(size_t(n), 0.0);
    for (int i = 0; i < n; ++i) sum[size_t(i) + 1] = sum[size_t(i)] + o.value[size_t(i)];
    auto mean = [&](int from, int to) { from = std::max(0, from); to = std::min(n, to); return to > from ? (sum[size_t(to)] - sum[size_t(from)]) / (to - from) : 0.0; };
    for (int i = 0; i < n; ++i) out[size_t(i)] = std::max(0.0, mean(i - 1, i + 2) - mean(i - wide, i + wide));
    return out;
}

double interpolated(const std::vector<double>& v, double at) {
    const int i = int(at);
    if (i < 0 || i + 1 >= int(v.size())) return 0;
    return v[size_t(i)] + (v[size_t(i) + 1] - v[size_t(i)]) * (at - i);
}

} // namespace

Tempo tempo(const Sample& s, double wanted) {
    const auto x = mono(s);
    if (x.size() < size_t(s.sampleRate)) return {};
    const Onsets o = onsets(x, s.sampleRate);
    const auto v = sharpened(o);
    const int n = int(v.size());
    double energy = 0;
    for (double e : v) energy += e * e;
    if (energy < 1e-3) return {};
    // One hit, or two, is not a beat
    const double top = *std::max_element(v.begin(), v.end());
    int hits = 0;
    for (int i = 0; i + 1 < n; ++i) hits += v[size_t(i)] > top * 0.15 && (i == 0 || v[size_t(i)] >= v[size_t(i) - 1]) && v[size_t(i)] > v[size_t(i) + 1];
    if (hits < 3) return {};
    wanted = std::clamp(wanted, 60.0, 200.0);

    // How much the sound looks like itself, a given time later
    const int longest = std::min(n * 3 / 4, int(o.perSecond * 60.0 / 55.0 * 8));
    std::vector<double> same(size_t(longest) + 2, 0.0);
    for (int lag = 1; lag <= longest; ++lag) {
        double sum = 0;
        for (int i = 0; i + lag < n; ++i) sum += v[size_t(i)] * v[size_t(i + lag)];
        same[size_t(lag)] = sum / energy * double(n) / double(n - lag);
    }
    // A tempo is likely when its beats, half bars and bars all find the same hits
    auto score = [&](double bpm, const std::vector<double>& same, double longest) {
        const double beat = 60.0 / bpm * o.perSecond;
        double sum = 0, weight = 0;
        for (const auto& [beats, w] : { std::pair(0.5, 0.35), std::pair(1.0, 1.0), std::pair(2.0, 0.9), std::pair(4.0, 1.0), std::pair(8.0, 0.5) }) {
            const double lag = beat * beats;
            if (lag >= longest) continue;
            sum += w * interpolated(same, lag);
            weight += w;
        }
        // Counted twice as fast or as slow, a beat is just as regular: closer to the project is better
        const double octaves = std::log2(bpm / wanted);
        return weight > 0 ? sum / weight * std::exp(-0.5 * octaves * octaves / (0.75 * 0.75)) : 0.0;
    };
    double best = 0, bestScore = 0;
    for (double bpm = 55; bpm <= 210; bpm *= 1.002) if (const double sc = score(bpm, same, longest); sc > bestScore) { bestScore = sc; best = bpm; }
    if (bestScore <= 0) return {};

    // A loop is cut on its beats: the tempo that gives a whole number of bars is the exact one. Its
    // end meets its start, so hits are compared around the corner too
    const double seconds = s.seconds();
    if (seconds <= 60) {
        const double loop = seconds * o.perSecond;
        const int around = int(loop);
        std::vector<double> circle(size_t(around) + 2, 0.0);
        for (int lag = 1; lag <= around; ++lag)
            for (int i = 0; i < std::min(n, around); ++i) {
                const double to = i + lag;
                circle[size_t(lag)] += v[size_t(i)] * interpolated(v, to < loop ? to : to - loop) / energy;
            }
        double exact = 0, exactScore = 0;
        for (int beats = 4; beats <= 256; beats += 4) {
            const double bpm = beats * 60.0 / seconds;
            if (bpm < 55 || bpm > 210) continue;
            if (const double sc = score(bpm, circle, loop); sc > exactScore) { exactScore = sc; exact = bpm; }
        }
        if (exactScore > 0.65 * bestScore) { best = exact; bestScore = std::max(bestScore, exactScore); }
    }
    if (bestScore < 0.2) return {};     // nothing regular enough
    if (std::abs(best - std::round(best)) < 0.15) best = std::round(best);
    return { best, float(std::clamp(bestScore, 0.0, 1.0)) };
}

Key key(const Sample& s) {
    constexpr int kSize = 8192;
    const auto x = mono(s);
    if (x.size() < size_t(s.sampleRate / 4)) return {};
    const auto window = hann(kSize);
    std::vector<std::complex<float>> a(kSize);
    std::array<double, 12> notes {};
    double tonal = 0, total = 0, notesAbove = 0, above = 0, kept = 0, moved = 0;
    std::vector<double> before;
    const int low = std::max(2, int(55.0 * kSize / s.sampleRate)), high = std::min(kSize / 2 - 2, int(2000.0 * kSize / s.sampleRate));
    const int mid = std::max(low, int(180.0 * kSize / s.sampleRate));     // above the body of a kick
    for (int at = 0; at == 0 || at + kSize / 2 < int(x.size()); at += kSize / 2) {
        for (int i = 0; i < kSize; ++i) a[size_t(i)] = at + i < int(x.size()) ? x[size_t(at + i)] * window[size_t(i)] : 0.f;
        fft(a);
        std::vector<double> m(size_t(high) + 2, 0.0);
        double loudest = 0;
        for (int k = low - 1; k <= high + 1; ++k) { m[size_t(k)] = std::abs(a[size_t(k)]); loudest = std::max(loudest, m[size_t(k)]); }
        for (int k = low; k <= high; ++k) total += m[size_t(k)];
        // Only the peaks: notes, not the noise between them
        for (int k = low; k <= high; ++k) {
            const double c = m[size_t(k)], l = m[size_t(k) - 1], r = m[size_t(k) + 1];
            if (c <= l || c < r || c < loudest * 0.03) continue;
            const double bin = k + 0.5 * (l - r) / (l - 2 * c + r);
            const double midi = 69 + 12 * std::log2(bin * s.sampleRate / kSize / 440.0);
            const double nearest = std::round(midi), off = std::abs(midi - nearest);
            notes[size_t((int(nearest) % 12 + 12) % 12)] += std::sqrt(c) * (1 - off);
            tonal += l + c + r;
            if (k >= mid) notesAbove += l + c + r;
        }
        for (int k = mid; k <= high; ++k) above += m[size_t(k)];
        // What stays from one moment to the next is held, not hit
        if (!before.empty()) for (int k = low; k <= high; ++k) { kept += std::min(m[size_t(k)], before[size_t(k)]); moved += std::max(m[size_t(k)], before[size_t(k)]); }
        before = std::move(m);
    }
    if (total <= 0 || tonal / total < 0.25) return {};

    // How often each note is heard in major and minor music (Krumhansl and Kessler)
    static constexpr double kMajor[] = { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
    static constexpr double kMinor[] = { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };
    auto likeness = [&](const double* profile, int root) {
        double mp = 0, mn = 0;
        for (int i = 0; i < 12; ++i) { mp += profile[i] / 12; mn += notes[size_t(i)] / 12; }
        double num = 0, dp = 0, dn = 0;
        for (int i = 0; i < 12; ++i) {
            const double p = profile[i] - mp, q = notes[size_t((root + i) % 12)] - mn;
            num += p * q; dp += p * p; dn += q * q;
        }
        return dn > 0 ? num / std::sqrt(dp * dn) : 0.0;
    };
    Key best;
    double top = 0;
    for (int root = 0; root < 12; ++root) {
        if (const double l = likeness(kMajor, root); l > top) { top = l; best = { root, ScaleType::Major, 0 }; }
        if (const double l = likeness(kMinor, root); l > top) { top = l; best = { root, ScaleType::Minor, 0 }; }
    }
    if (top < 0.5) return {};
    best.confidence = float(top);
    best.melodic = float(std::max(above > 0 ? notesAbove / above : 0.0, moved > 0 ? kept / moved : 0.0));
    return best;
}

Key keyInName(const QString& path) {
    // A letter alone could be anything ("Kick A"): it takes a sharp, a flat, "m", "min" or "maj"
    // or parentheses, as in the sounds of Halfstar ("808 (C)")
    static const QRegularExpression one(QStringLiteral("\\(([A-G])([#b]?)(m)?-?\\d?\\)"));
    static const QRegularExpression re(QStringLiteral("(?:^|[^A-Za-z#])([A-G])([#b]?) ?(m|min|minor|Min|Minor|maj|major|Maj|Major)?(?![A-Za-z#])"));
    const auto rootOf = [](const QRegularExpressionMatch& m) {
        static constexpr int kNote[] = { 9, 11, 0, 2, 4, 5, 7 };    // A to G
        const QString sign = m.captured(2);
        return (kNote[m.captured(1)[0].unicode() - 'A'] + (sign == QStringLiteral("#") ? 1 : sign == QStringLiteral("b") ? 11 : 0)) % 12;
    };
    const QString name = QFileInfo(path).completeBaseName();
    if (const auto m = one.match(name); m.hasMatch()) return { rootOf(m), m.captured(3).isEmpty() ? ScaleType::None : ScaleType::Minor, 1.f, 1.f };
    auto it = re.globalMatch(name);
    while (it.hasNext()) {
        const auto m = it.next();
        const QString mode = m.captured(3);
        if (m.captured(2).isEmpty() && mode.isEmpty()) continue;
        const bool minor = mode == QStringLiteral("m") || mode.startsWith(QStringLiteral("min"), Qt::CaseInsensitive);
        return { rootOf(m), minor ? ScaleType::Minor : ScaleType::Major, 1.f, 1.f };
    }
    return {};
}

bool fits(const Key& key, int root, ScaleType scale) {
    if (!key.valid()) return false;
    return key.scale == ScaleType::None ? noteInScale(key.root, root, scale) : semitonesTo(key, root, scale) == 0;
}

int semitonesTo(const Key& from, int root, ScaleType scale) {
    if (!from.valid()) return 0;
    // Everything is compared by the major key that has the same notes
    auto majorRoot = [](int r, ScaleType sc) {
        switch (sc) {
        case ScaleType::Minor: case ScaleType::HarmonicMinor: case ScaleType::MinorPentatonic: return (r + 3) % 12;
        case ScaleType::Phrygian: return (r + 8) % 12;
        case ScaleType::Dorian: return (r + 10) % 12;
        default: return r;
        }
    };
    int d = (majorRoot(root, scale) - majorRoot(from.root, from.scale) + 12) % 12;
    return d > 6 ? d - 12 : d;
}

// The notes of a sound, moment by moment, with how loud they are. overlap: how many windows there are
// in the time of one. missed: how loud the moments without a note are, together
static std::vector<std::pair<double, double>> moments(const Sample& s, int overlap, double* missed = nullptr) {
    // YIN (de Cheveigné and Kawahara): the shortest time after which the wave repeats itself
    const auto x = mono(s, 6);
    const float sr = s.sampleRate;
    const int longest = int(sr / 30), shortest = std::max(2, int(sr / 2000)), size = longest * 2;
    if (int(x.size()) < size + longest) return {};
    float peak = 0;
    for (float v : x) peak = std::max(peak, std::abs(v));
    if (peak < 1e-4f) return {};
    std::vector<std::pair<double, double>> found;   // key, weight
    std::vector<double> d(size_t(longest) + 2, 0.0);
    const int step = std::max(size / overlap, int(x.size()) / 40);
    for (int at = 0; at + size + longest < int(x.size()); at += step) {
        double level = 0;
        for (int i = 0; i < size; i += 4) level += double(x[size_t(at + i)]) * x[size_t(at + i)];
        level = std::sqrt(level * 4 / size);
        if (level < peak * 0.05) continue;
        double running = 0;
        d[0] = 1;
        for (int lag = 1; lag <= longest + 1; ++lag) {
            double sum = 0;
            for (int i = 0; i < size; i += 2) { const double e = double(x[size_t(at + i)]) - x[size_t(at + i + lag)]; sum += e * e; }
            running += sum;
            d[size_t(lag)] = running > 0 ? sum * lag / running : 1;
        }
        int lag = shortest;
        while (lag < longest && d[size_t(lag)] > 0.15) ++lag;
        if (lag >= longest) { if (missed) *missed += level; continue; }
        while (lag + 1 < longest && d[size_t(lag) + 1] < d[size_t(lag)]) ++lag;
        const double l = d[size_t(lag) - 1], c = d[size_t(lag)], r = d[size_t(lag) + 1], bend = l - 2 * c + r;
        const double period = lag + (bend > 1e-12 ? 0.5 * (l - r) / bend : 0.0);
        found.push_back({ 69 + 12 * std::log2(sr / period / 440.0), level });
    }
    return found;
}

double drumNote(const Sample& s) {
    double missed = 0, best = 0, note = -1, all = 0;
    const auto found = moments(s, 8, &missed);
    for (const auto& f : found) all += f.second;
    // Where it stays the longest, and the loudest: a slide does not stay anywhere
    for (const auto& f : found) {
        double near = 0, sum = 0;
        for (const auto& o : found) if (const double away = std::abs(o.first - f.first); away < 0.7) { near += o.second; sum += o.second * o.first; }
        if (near > best) { best = near; note = sum / near; }
    }
    return best > 0.35 * (all + missed) ? note : -1;
}

double note(const Sample& s) {
    auto found = moments(s, 2);
    if (found.empty()) return -1;
    // The middle one, by loudness: the slide at the start of an 808 or a wrong octave does not count
    std::sort(found.begin(), found.end());
    double all = 0, sum = 0;
    for (const auto& f : found) all += f.second;
    for (const auto& f : found) if ((sum += f.second) >= all / 2) return f.first;
    return found.back().first;
}

double loopTempo(const Sample& s, double projectBpm) {
    if (const double named = SampleCache::bpmInName(s.path); named > 0) return named;
    if (s.seconds() <= 1.0) return 0;
    if (const Tempo t = tempo(s, projectBpm); t.confidence > 0.33f) return t.bpm;
    // No beat to hear (a pad, a voice): only a length that already fits the project makes it a loop
    const double guess = SampleCache::guessBpm(s.path, s.seconds(), projectBpm);
    return std::abs(guess - projectBpm) < projectBpm * 0.01 ? projectBpm : 0;
}

Timbre timbre(const Sample& s) {
    constexpr int kSize = 2048, kBands = 10;
    Timbre t {};
    const float sr = s.sampleRate;
    // The first eight seconds: a loop has shown what it is made of
    const int n = std::min(s.frames(), int(8 * sr));
    if (n < 64) return t;
    std::vector<float> x(size_t(n), 0.f);
    for (int i = 0; i < n; ++i) x[size_t(i)] = 0.5f * (s.left[size_t(i)] + s.right[size_t(i)]);

    const auto window = hann(kSize);
    std::vector<std::complex<float>> a(kSize);
    std::vector<double> power(kSize / 2, 0.0);
    std::array<int, kBands + 1> edge {};
    for (int b = 0; b <= kBands; ++b) edge[size_t(b)] = std::clamp(int(40.0 * std::pow(400.0, double(b) / kBands) * kSize / sr), 1, kSize / 2);
    double noise = 0, weight = 0;
    for (int at = -kSize / 2; at < n; at += kSize / 2) {
        for (int i = 0; i < kSize; ++i) a[size_t(i)] = at + i >= 0 && at + i < n ? x[size_t(at + i)] * window[size_t(i)] : 0.f;
        fft(a);
        double sum = 0, logs = 0;
        int count = 0;
        for (int k = 1; k < kSize / 2; ++k) {
            const double e = std::norm(a[size_t(k)]) + 1e-9;
            power[size_t(k)] += e;
            if (k >= edge[2] && k < edge[9]) { sum += e; logs += std::log(e); ++count; }
        }
        // Spectral flatness: 1 for noise, near 0 for notes
        noise += std::exp(logs / count) / (sum / count) * std::sqrt(sum);
        weight += std::sqrt(sum);
    }
    std::array<double, kBands> band {};
    double all = 1e-12;
    for (int b = 0; b < kBands; ++b) {
        for (int k = edge[size_t(b)]; k < std::max(edge[size_t(b)] + 1, edge[size_t(b) + 1]); ++k) band[size_t(b)] += power[size_t(k)];
        all += band[size_t(b)];
    }
    // 12 dB in a band is a clear difference; what is 48 dB below the rest is not heard
    for (int b = 0; b < kBands; ++b) t[size_t(b)] = float(std::max(-48.0, 10 * std::log10(band[size_t(b)] / all + 1e-12)) / 12.0);

    // Envelope, in steps of 5 ms: length until the sound has gone, attack, and how full it is in between
    const int step = std::max(1, int(sr * 0.005f));
    std::vector<float> level;
    for (int i = 0; i < n; i += step) {
        float m = 0;
        for (int k = i; k < std::min(n, i + step); ++k) m = std::max(m, std::abs(x[size_t(k)]));
        level.push_back(m);
    }
    const auto top = std::max_element(level.begin(), level.end());
    if (*top <= 0) return t;
    int first = 0, last = int(level.size()) - 1;
    while (level[size_t(first)] < *top * 0.05f) ++first;
    while (last > first && level[size_t(last)] < *top * 0.02f) --last;
    double full = 0;
    for (int i = first; i <= last; ++i) full += level[size_t(i)] / *top;
    const double length = std::max(1, last - first + 1);
    t[kBands] = float(std::log2(length * 0.005));                                                   // twice as long: 1
    t[kBands + 1] = float(std::log2(1.0 + (int(top - level.begin()) - first) * 0.005 / 0.01) / 2);  // 0 for a hit
    t[kBands + 2] = float(full / length * 3);
    t[kBands + 3] = float(std::sqrt(weight > 0 ? noise / weight : 0) * 4);
    return t;
}

float difference(const Timbre& a, const Timbre& b) {
    float sum = 0;
    for (size_t i = 0; i < a.size(); ++i) sum += (a[i] - b[i]) * (a[i] - b[i]) * (i < 10 ? 0.35f : 1.f);
    return std::sqrt(sum);
}

} // namespace halfstar::analysis
