#include "SampleAnalysis.h"
#include "Fft.h"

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
    double tonal = 0, total = 0;
    const int low = std::max(2, int(55.0 * kSize / s.sampleRate)), high = std::min(kSize / 2 - 2, int(2000.0 * kSize / s.sampleRate));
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
        }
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
    return best;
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

double note(const Sample& s) {
    // YIN (de Cheveigné and Kawahara): the shortest time after which the wave repeats itself
    const auto x = mono(s, 6);
    const float sr = s.sampleRate;
    const int longest = int(sr / 30), shortest = std::max(2, int(sr / 2000)), size = longest * 2;
    if (int(x.size()) < size + longest) return -1;
    float peak = 0;
    for (float v : x) peak = std::max(peak, std::abs(v));
    if (peak < 1e-4f) return -1;
    std::vector<std::pair<double, double>> found;   // key, weight
    std::vector<double> d(size_t(longest) + 2, 0.0);
    const int step = std::max(size / 2, int(x.size()) / 40);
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
        if (lag >= longest) continue;
        while (lag + 1 < longest && d[size_t(lag) + 1] < d[size_t(lag)]) ++lag;
        const double l = d[size_t(lag) - 1], c = d[size_t(lag)], r = d[size_t(lag) + 1], bend = l - 2 * c + r;
        const double period = lag + (bend > 1e-12 ? 0.5 * (l - r) / bend : 0.0);
        found.push_back({ 69 + 12 * std::log2(sr / period / 440.0), level });
    }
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

std::vector<double> hits(const Sample& s) {
    const double sr = s.sampleRate;
    const int hop = std::max(1, int(sr * 0.001)), n = s.frames(), frames = n / hop;
    if (frames < 30) return {};
    // Loudness of every millisecond, over the next five
    std::vector<double> energy(size_t(frames), 0.0), level(size_t(frames), 0.0);
    for (int f = 0; f < frames; ++f)
        for (int i = f * hop; i < (f + 1) * hop; ++i) energy[size_t(f)] += double(s.left[size_t(i)]) * s.left[size_t(i)] + double(s.right[size_t(i)]) * s.right[size_t(i)];
    double loudest = 0;
    for (int f = 0; f < frames; ++f) {
        double sum = 0;
        for (int k = f; k < std::min(frames, f + 5); ++k) sum += energy[size_t(k)];
        level[size_t(f)] = sum;
        loudest = std::max(loudest, sum);
    }
    if (loudest < 1e-9) return {};
    for (double& v : level) v = 10 * std::log10(v / loudest + 1e-6);     // 60 dB of room
    // How much louder it is than just before: the mean of 5 to 35 ms ago, so that the turns of a
    // bass note are no hits
    std::vector<double> rise(size_t(frames), 0.0);
    double sum = 0;
    for (int f = 0; f < frames; ++f) {
        if (f >= 5) sum += level[size_t(f - 5)];
        if (f >= 35) sum -= level[size_t(f - 35)];
        const int count = std::clamp(f - 4, 0, 30);
        rise[size_t(f)] = level[size_t(f)] - (count ? sum / count : -60.0);
    }
    std::vector<double> out;
    constexpr int APART = 70;       // ms between two hits
    for (int f = 0; f < frames; ++f) {
        if (rise[size_t(f)] < 9 || level[size_t(f)] < -38) continue;
        int top = f;                // the steepest place around
        for (int k = f; k < std::min(frames, f + 40); ++k) if (rise[size_t(k)] > rise[size_t(top)]) top = k;
        // Back to where it begins: the first sample that comes out of what was heard before
        const int from = std::max(0, (top - 25) * hop), to = std::min(n, (top + 6) * hop);
        float peak = 0, before = 0;
        for (int i = top * hop; i < to; ++i) peak = std::max(peak, std::abs(s.left[size_t(i)]) + std::abs(s.right[size_t(i)]));
        for (int i = std::max(0, from - 10 * hop); i < from; ++i) before = std::max(before, std::abs(s.left[size_t(i)]) + std::abs(s.right[size_t(i)]));
        const float limit = std::max(peak * 0.12f, std::min(before * 1.2f, peak * 0.8f));
        int at = from;
        while (at < to - 1 && std::abs(s.left[size_t(at)]) + std::abs(s.right[size_t(at)]) < limit) ++at;
        const double second = at / sr;
        // The start of the file is no hit: nothing was there before
        if (second > 0.003 && (out.empty() || second - out.back() >= APART * 0.001)) out.push_back(second);
        f = top + APART;
    }
    return out;
}

} // namespace halfstar::analysis
