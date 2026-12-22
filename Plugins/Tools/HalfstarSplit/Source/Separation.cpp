#include "Separation.h"
#include "halfstar/kit/Convolver.h"

#include <algorithm>
#include <cmath>
#include <deque>
#include <memory>

namespace halfstar::separation {

namespace {

constexpr float PI = 3.14159265358979f;

// A moment of the sound: both sides in one transform, the left one real and the right one imaginary
struct Frame {
    std::vector<float> re, im;
    std::vector<float> level;       // of each frequency, both sides together
    std::vector<float> power;       // the square of it
    std::vector<float> common;      // what the sides share: as much as `power` when they are the same
};

using Around = std::vector<const Frame*>;   // the one that is changed is in the middle
using Change = std::function<void(const Around& around, std::vector<float>& gain)>;     // gain of each frequency, 1 to begin with

float median(std::vector<float>& v) {
    const auto middle = v.begin() + long(v.size() / 2);
    std::nth_element(v.begin(), middle, v.end());
    return *middle;
}

// Changes the spectrum of a sound, frame by frame, with `reach` frames known before and after each one.
// Only these are in memory, however long the sound is
bool filter(const Stereo& in, Stereo& out, int size, int reach, const Change& change, const Progress& progress) {
    const int n = int(in.left.size()), hop = size / 4, bins = size / 2 + 1, frames = (n + size - hop + hop - 1) / hop;
    const dsp::Fft fft(size);
    std::vector<float> window(static_cast<size_t>(size)), gain(static_cast<size_t>(bins)), re(static_cast<size_t>(size)), im(static_cast<size_t>(size));
    for (int i = 0; i < size; ++i) window[size_t(i)] = std::sin(PI * (float(i) + 0.5f) / float(size));
    out.left.assign(size_t(n), 0.f);
    out.right.assign(size_t(n), 0.f);
    const auto read = [&](int index) {
        auto f = std::make_unique<Frame>();
        f->re.assign(size_t(size), 0.f);
        f->im.assign(size_t(size), 0.f);
        for (auto* v : { &f->level, &f->power, &f->common }) v->assign(size_t(bins), 0.f);
        if (index < 0 || index >= frames) return f;
        const int from = index * hop - (size - hop);
        for (int i = std::max(0, -from); i < size && from + i < n; ++i) {
            f->re[size_t(i)] = in.left[size_t(from + i)] * window[size_t(i)];
            f->im[size_t(i)] = in.right[size_t(from + i)] * window[size_t(i)];
        }
        fft.forward(f->re.data(), f->im.data());
        for (int k = 0; k < bins; ++k) {
            const size_t a = size_t(k), b = size_t((size - k) % size);
            f->power[a] = 0.5f * (f->re[a] * f->re[a] + f->im[a] * f->im[a] + f->re[b] * f->re[b] + f->im[b] * f->im[b]);
            f->common[a] = f->re[a] * f->im[b] + f->im[a] * f->re[b];
            f->level[a] = std::sqrt(f->power[a]);
        }
        return f;
    };
    std::deque<std::unique_ptr<Frame>> known;
    for (int i = -reach; i < reach; ++i) known.push_back(read(i));
    Around around(static_cast<size_t>(2 * reach + 1));
    const float scale = 0.5f / float(size);     // the squares of the windows that overlap add up to 2
    for (int t = 0; t < frames; ++t) {
        if (t % 64 == 0 && progress && !progress(double(t) / frames)) return false;
        known.push_back(read(t + reach));
        for (size_t i = 0; i < around.size(); ++i) around[i] = known[i].get();
        std::fill(gain.begin(), gain.end(), 1.f);
        change(around, gain);
        const Frame& now = *known[size_t(reach)];
        for (int k = 0; k < size; ++k) {
            const float g = gain[size_t(k < bins ? k : size - k)];
            re[size_t(k)] = now.re[size_t(k)] * g;
            im[size_t(k)] = now.im[size_t(k)] * g;
        }
        fft.inverse(re.data(), im.data());
        const int from = t * hop - (size - hop);
        for (int i = std::max(0, -from); i < size && from + i < n; ++i) {
            out.left[size_t(from + i)] += re[size_t(i)] * window[size_t(i)] * scale;
            out.right[size_t(from + i)] += im[size_t(i)] * window[size_t(i)] * scale;
        }
        known.pop_front();
    }
    return true;
}

// How much of each frequency lasts, against how much is a hit: the medians along time and along frequency
struct Shapes {
    int step;                       // frames between those that are looked at
    int narrow, wide;               // frequencies on each side: fewer for low ones, where a kick has only a few
    std::vector<float> lasting, hit, some {};

    void measure(const Around& around) {
        const Frame& now = *around[around.size() / 2];
        const int bins = int(now.level.size());
        lasting.resize(size_t(bins));
        hit.resize(size_t(bins));
        for (int k = 0; k < bins; ++k) {
            some.clear();
            for (size_t i = 0; i < around.size(); i += size_t(step)) some.push_back(around[i]->level[size_t(k)]);
            lasting[size_t(k)] = median(some);
            const int spread = std::clamp(k / 2, narrow, wide);
            some.assign(now.level.begin() + std::max(0, k - spread), now.level.begin() + std::min(bins, k + spread + 1));
            hit[size_t(k)] = median(some);
        }
    }
};

float share(float wanted, float other) {
    const float a = wanted * wanted, b = other * other;
    return a + b > 1e-20f ? a / (a + b) : 0.f;
}

Stereo without(const Stereo& all, const Stereo& part) {
    Stereo out = all;
    for (size_t i = 0; i < out.left.size(); ++i) { out.left[i] -= part.left[i]; out.right[i] -= part.right[i]; }
    return out;
}

// Smoothly from 0 to 1 between two frequencies, or two levels
float rise(float x, float from, float to) {
    const float t = std::clamp((x - from) / (to - from), 0.f, 1.f);
    return t * t * (3 - 2 * t);
}

struct Splitter {
    float sampleRate;
    int large;                      // long frames tell notes apart, short ones tell when a hit is

    explicit Splitter(float sr) : sampleRate(sr), large(sr > 70000 ? 8192 : 4096) {}
    float hertz(size_t bin, int size) const { return float(bin) * sampleRate / float(size); }

    // Notes are taken away first, with long frames; hits are then found in what is left, with short ones
    bool drums(const Stereo& in, Stereo& out, const Progress& p) const {
        Stereo notes;
        Shapes slow { 1, 4, int(250 * float(large) / sampleRate) };
        const bool heard = filter(in, notes, large, 8, [&](const Around& around, std::vector<float>& gain) {
            slow.measure(around);
            for (size_t k = 0; k < gain.size(); ++k) gain[k] = share(slow.lasting[k], 1.8f * slow.hit[k]);
        }, [&](double x) { return p(x * 0.5); });
        if (!heard) return false;
        const Stereo rest = without(in, notes);
        Shapes fast { 3, 2, 6 };
        return filter(rest, out, large / 4, 24, [&](const Around& around, std::vector<float>& gain) {
            fast.measure(around);
            for (size_t k = 0; k < gain.size(); ++k) gain[k] = share(fast.hit[k], 0.7f * fast.lasting[k]);
        }, [&](double x) { return p(0.5 + x * 0.5); });
    }

    // Gains that only depend on the frequency
    bool band(const Stereo& in, Stereo& out, const std::function<float(float)>& gainAt, const Progress& p) const {
        std::vector<float> gains(static_cast<size_t>(large / 2 + 1));
        for (size_t k = 0; k < gains.size(); ++k) gains[k] = gainAt(hertz(k, large));
        return filter(in, out, large, 0, [&](const Around&, std::vector<float>& gain) { gain = gains; }, p);
    }

    // What both sides have in common, above a frequency
    bool middle(const Stereo& in, Stereo& out, float above, const Progress& p) const {
        return filter(in, out, large, 2, [&](const Around& around, std::vector<float>& gain) {
            const size_t bins = gain.size();
            for (size_t k = 0; k < bins; ++k) {
                float common = 0, power = 0;
                for (const Frame* f : around)
                    for (size_t b = k ? k - 1 : 0; b <= std::min(k + 1, bins - 1); ++b) { common += f->common[b]; power += f->power[b]; }
                const float same = power > 1e-20f ? common / power : 0.f;
                gain[k] = rise(same, 0.7f, 0.97f) * (above > 0 ? rise(hertz(k, large), above * 0.75f, above * 1.25f) : 1.f);
            }
        }, p);
    }
};

} // namespace

bool isMono(const Stereo& s) {
    double sides = 0, all = 0;
    for (size_t i = 0; i < s.left.size(); ++i) { const double d = s.left[i] - s.right[i]; sides += d * d; all += double(s.left[i]) * s.left[i] + double(s.right[i]) * s.right[i]; }
    return sides < all * 1e-6;
}

std::vector<Piece> split(const Stereo& sound, float sampleRate, Way way, const Progress& progress) {
    const Splitter by(sampleRate);
    const Progress tell = progress ? progress : [](double) { return true; };
    const auto stage = [&](double from, double to) { return Progress([&tell, from, to](double x) { return tell(from + (to - from) * x); }); };
    Stereo a, b;
    switch (way) {
    case Way::DrumsNotes: {
        if (!by.drums(sound, a, tell)) return {};
        Stereo rest = without(sound, a);
        return { { QStringLiteral("drums"), std::move(a) }, { QStringLiteral("notes"), std::move(rest) } };
    }
    case Way::DrumsBassRest: {
        if (!by.drums(sound, a, stage(0, 0.85))) return {};
        const Stereo notes = without(sound, a);
        if (!by.band(notes, b, [](float hz) { return 1 - rise(hz, 140, 260); }, stage(0.85, 1))) return {};
        Stereo rest = without(notes, b);
        return { { QStringLiteral("drums"), std::move(a) }, { QStringLiteral("bass"), std::move(b) }, { QStringLiteral("notes"), std::move(rest) } };
    }
    case Way::VoiceMusic: {
        if (!by.drums(sound, a, stage(0, 0.75)) || !by.middle(without(sound, a), b, 110, stage(0.75, 1))) return {};
        Stereo rest = without(sound, b);
        return { { QStringLiteral("voice"), std::move(b) }, { QStringLiteral("music"), std::move(rest) } };
    }
    default: {
        if (!by.middle(sound, a, 0, tell)) return {};
        Stereo rest = without(sound, a);
        return { { QStringLiteral("middle"), std::move(a) }, { QStringLiteral("sides"), std::move(rest) } };
    }
    }
}

} // namespace halfstar::separation
