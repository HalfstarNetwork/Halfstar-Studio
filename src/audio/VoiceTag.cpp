#include "VoiceTag.h"

#include <algorithm>
#include <cmath>

namespace halfstar::voicetag {

static constexpr float kDuck = 0.5f;            // the music under the voice, -6 dB
static constexpr float kLoud = 0.35f;           // the voice, over its loud moments
static constexpr float kCeiling = 0.89f;        // -1 dB

// The level of the moments that are not silent: a tag may begin or end with nothing
static float loudness(const std::vector<float>& l, const std::vector<float>& r) {
    float peak = 0;
    for (size_t i = 0; i < l.size(); ++i) peak = std::max({ peak, std::abs(l[i]), std::abs(r[i]) });
    double sum = 0;
    size_t count = 0;
    for (size_t i = 0; i + 480 <= l.size(); i += 480) {
        double e = 0;
        for (size_t k = i; k < i + 480; ++k) e += double(l[k]) * l[k] + double(r[k]) * r[k];
        if (std::sqrt(e / 960) > peak * 0.05) { sum += e; count += 960; }
    }
    return count ? float(std::sqrt(sum / double(count))) : 0.f;
}

int say(std::vector<float>& L, std::vector<float>& R, int rate, const Sample& tag, const std::vector<long long>& at) {
    if (tag.frames() < 2 || tag.sampleRate <= 0 || rate <= 0) return 0;
    // At the rate of the song
    const double step = double(tag.sampleRate) / rate;
    const size_t length = size_t((tag.frames() - 1) / step);
    std::vector<float> l(length), r(length);
    for (size_t i = 0; i < length; ++i) {
        const double pos = double(i) * step;
        const size_t k = size_t(pos), next = std::min(k + 1, size_t(tag.frames()) - 1);
        const float t = float(pos - double(k));
        l[i] = tag.left[k] + (tag.left[next] - tag.left[k]) * t;
        r[i] = tag.right[k] + (tag.right[next] - tag.right[k]) * t;
    }
    const float own = loudness(l, r);
    if (own < 1e-5f) return 0;
    const float gain = kLoud / own * 0.7f;
    const long long before = rate / 20, after = rate / 4;       // the music goes down quickly, and comes back slowly
    int heard = 0;
    long long free = 0;                                          // the voice never speaks over itself
    for (const long long start : at) {
        if (start < free || start + (long long)length > (long long)L.size()) continue;
        const long long from = std::max(0LL, start - before), to = std::min((long long)L.size(), start + (long long)length + after);
        // How much of the music is held back here, from 0 to 1
        const auto held = [&](long long i) {
            if (i < start) return start == from ? 1.f : float(i - from) / float(start - from);
            const long long left = i - start - (long long)length;
            return left < 0 ? 1.f : 1.f - float(left) / float(after);
        };
        const auto voice = [&](const std::vector<float>& v, long long i) { return i >= start && i - start < (long long)length ? v[size_t(i - start)] * gain : 0.f; };
        float peak = 0;
        for (long long i = from; i < to; ++i) {
            const float duck = 1.f - held(i) * (1.f - kDuck);
            peak = std::max({ peak, std::abs(L[size_t(i)] * duck + voice(l, i)), std::abs(R[size_t(i)] * duck + voice(r, i)) });
        }
        // Both together may be too loud: they come down together, and the song around stays as it is
        const float fit = peak > kCeiling ? kCeiling / peak : 1.f;
        for (long long i = from; i < to; ++i) {
            const float h = held(i), duck = 1.f - h * (1.f - kDuck), all = 1.f - h * (1.f - fit);
            L[size_t(i)] = (L[size_t(i)] * duck + voice(l, i)) * all;
            R[size_t(i)] = (R[size_t(i)] * duck + voice(r, i)) * all;
        }
        free = to;
        ++heard;
    }
    return heard;
}

} // namespace halfstar::voicetag
