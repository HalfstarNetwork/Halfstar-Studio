// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
#pragma once
// How places sound: their impulse response, computed from their size and their walls.
//
// Rooms: the first reflections are found with the image source method (Allen and Berkley, 1979),
// then a noise that dies at a speed of its own in four bands, as loud as the theory of diffuse
// fields says it is. Plates and springs: dispersion, the high notes and the low ones do not travel
// at the same speed. All from physics and noise: no recording is used.
#include "halfstar/kit/Dsp.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace halfstar::places {

enum class Kind { Room, Plate, Spring, Reverse, Gated, Own };

struct Place {
    const char* name;
    Kind kind;
    float x, y, z;              // metres
    float decay;                // seconds to lose 60 dB, around 1 kHz
    float low, high, air;       // the same below 300 Hz, above 1.5 kHz and above 5 kHz: times decay
};
inline constexpr Place PLACES[] = {
    { "Vocal booth", Kind::Room, 2.1f, 1.7f, 2.3f, 0.16f, 1.5f, 0.75f, 0.5f },
    { "Bedroom", Kind::Room, 4.2f, 3.4f, 2.5f, 0.38f, 1.4f, 0.8f, 0.55f },
    { "Bathroom", Kind::Room, 2.9f, 2.2f, 2.5f, 0.9f, 0.7f, 0.95f, 0.7f },
    { "Studio", Kind::Room, 9.f, 7.f, 4.2f, 0.65f, 1.15f, 0.9f, 0.7f },
    { "Garage", Kind::Room, 7.f, 6.f, 2.8f, 1.3f, 0.8f, 0.85f, 0.5f },
    { "Club", Kind::Room, 19.f, 13.f, 5.f, 1.1f, 1.5f, 0.75f, 0.45f },
    { "Tunnel", Kind::Room, 90.f, 6.f, 4.5f, 3.4f, 1.1f, 0.6f, 0.3f },
    { "Concert hall", Kind::Room, 42.f, 24.f, 16.f, 2.1f, 1.25f, 0.8f, 0.45f },
    { "Church", Kind::Room, 58.f, 22.f, 24.f, 4.6f, 1.1f, 0.7f, 0.35f },
    { "Plate", Kind::Plate, 2.f, 1.f, 1.f, 1.9f, 1.3f, 0.8f, 0.55f },
    { "Spring", Kind::Spring, 1.f, 1.f, 1.f, 2.2f, 1.f, 0.7f, 0.3f },
    { "Reverse", Kind::Reverse, 30.f, 20.f, 12.f, 1.3f, 1.f, 0.85f, 0.6f },
    { "Gated", Kind::Gated, 20.f, 14.f, 8.f, 0.32f, 1.f, 0.9f, 0.7f },
    { "Your own", Kind::Own, 1.f, 1.f, 1.f, 1.f, 1.f, 1.f, 1.f },        // an impulse response from a file
};
constexpr int PLACE_COUNT = int(sizeof PLACES / sizeof *PLACES);
constexpr float LONGEST = 9.f;      // seconds

struct Shape {
    int place = 3;
    float size = 1, decay = 1;      // times those of the place
    float distance = 0.5f;          // 0: close to the walls that answer first, 1: only the tail
    float brightness = 0.5f;
    bool operator==(const Shape&) const = default;
};

inline bool isOwn(const Shape& s) { return PLACES[std::clamp(s.place, 0, PLACE_COUNT - 1)].kind == Kind::Own; }

// A recorded response, or any sound used as one
struct Recording {
    std::array<std::vector<float>, 2> side;
    float sampleRate = 48000;
    int samples() const { return int(side[0].size()); }
};

struct Response {
    std::array<std::vector<float>, 2> side;
    int samples() const { return int(side[0].size()); }
};

namespace detail {

struct Band { dsp::Biquad low, high; dsp::Rng noise; };

// Noise that dies at the speed of each band. from, full: seconds where it begins and is complete
inline void addTail(std::vector<float>& out, float sr, uint32_t seed, const std::array<float, 4>& times, float level, float from, float full) {
    static constexpr float edges[3] = { 300, 1500, 5000 };
    std::array<Band, 4> bands;
    std::array<float, 4> gain, fall;
    for (size_t b = 0; b < 4; ++b) {
        // Its own noise: two halves of the same one would cancel out where the bands meet
        bands[b].noise.s = seed * uint32_t(2 * b + 1) + uint32_t(b);
        if (b > 0) bands[b].low.set(dsp::Biquad::HighPass, sr, edges[b - 1], 0.7071f);
        if (b < 3) bands[b].high.set(dsp::Biquad::LowPass, sr, edges[b], 0.7071f);
        fall[b] = std::exp(-6.9078f / (times[b] * sr));     // 60 dB
        gain[b] = level * std::exp(-6.9078f * from / times[b]);
    }
    const int begin = int(from * sr);
    for (int i = begin; i < int(out.size()); ++i) {
        const float t = float(i) / sr;
        const float rise = t >= full ? 1.f : std::max(0.f, t - from) / std::max(1e-6f, full - from);
        float sum = 0;
        for (size_t b = 0; b < 4; ++b) {
            float v = bands[b].noise.next() * 1.7320508f;       // a variance of 1
            if (b > 0) v = bands[b].low.process(v);
            if (b < 3) v = bands[b].high.process(v);
            sum += v * gain[b];
            gain[b] *= fall[b];
        }
        out[size_t(i)] += sum * std::sqrt(rise);
    }
}

inline void addRoom(Response& r, const Place& p, const Shape& s, float sr, const std::array<float, 4>& times) {
    constexpr float SPEED = 343, PI = 3.14159265f;
    const float x = p.x * s.size, y = p.y * s.size, z = p.z * s.size;
    const float volume = x * y * z, surface = 2 * (x * y + y * z + x * z);
    const float absorbed = std::clamp(0.161f * volume / (surface * times[1]), 0.02f, 0.9f);     // Sabine
    const float wall = std::sqrt(1 - absorbed);
    // The sound and the ears, neither in the middle nor on a line with a wall
    const std::array<float, 3> room { x, y, z }, from { x * 0.31f, y * 0.43f, z * 0.41f };
    const std::array<float, 3> ears { x * (0.31f + 0.12f + 0.3f * s.distance), y * 0.54f, z * 0.47f };
    const float direct = std::hypot(ears[0] - from[0], ears[1] - from[1], ears[2] - from[2]);
    const float mixing = std::clamp(2.2e-3f * std::sqrt(volume), 0.012f, 0.11f);     // when the reflections can no longer be told apart
    const float early = 1.5f - s.distance, late = 0.5f + s.distance;

    // Reflections, by the number of walls they met: each wall takes a little of the high notes
    constexpr int ORDERS = 7;
    const int reach = std::min(r.samples(), int(mixing * sr) + int(0.003f * sr));
    std::array<std::array<std::vector<float>, ORDERS + 1>, 2> met;
    for (auto& side : met) for (auto& m : side) m.assign(size_t(reach) + 2, 0.f);
    const float radius = direct + mixing * SPEED;
    std::array<int, 3> most;
    for (size_t a = 0; a < 3; ++a) most[a] = std::min(ORDERS, int(radius / (2 * room[a])) + 1);
    for (int i = -most[0]; i <= most[0]; ++i) for (int j = -most[1]; j <= most[1]; ++j) for (int k = -most[2]; k <= most[2]; ++k)
        for (int flip = 0; flip < 8; ++flip) {
            const std::array<int, 3> cell { i, j, k };
            std::array<float, 3> to;
            int walls = 0;
            for (size_t a = 0; a < 3; ++a) {
                const int f = (flip >> a) & 1;
                to[a] = 2 * float(cell[a]) * room[a] + (f ? -from[a] : from[a]) - ears[a];
                walls += std::abs(2 * cell[a] - f);
            }
            if (walls == 0 || walls > ORDERS) continue;
            const float far = std::hypot(to[0], to[1], to[2]), t = (far - direct) / SPEED;
            if (t < 0 || t > mixing) continue;
            const float fade = std::min(1.f, 2 * (1 - t / mixing));
            const float gain = std::pow(wall, float(walls)) / std::max(0.5f, far) * std::sqrt(fade) * early;
            const float around = std::atan2(to[1], -to[0]);
            for (size_t c = 0; c < 2; ++c) {
                // Two microphones 30 cm apart, each turned to its side
                const float at = (t + (c ? 1.f : -1.f) * std::sin(around) * 0.00044f + 0.0005f) * sr;
                const float heard = 0.55f + 0.45f * std::cos(around - (c ? -0.96f : 0.96f) * PI / 3);
                const int whole = int(at);
                if (whole < 0 || whole >= reach) continue;
                met[c][size_t(walls)][size_t(whole)] += gain * heard * (1 - (at - float(whole)));
                met[c][size_t(walls)][size_t(whole) + 1] += gain * heard * (at - float(whole));
            }
        }
    const float open = std::clamp(times[3] / times[1], 0.1f, 1.f);
    const float soft = std::exp(-dsp::TWO_PI * (2500 + 13000 * open) / sr);
    for (size_t c = 0; c < 2; ++c) {
        std::vector<float> sum(size_t(reach) + 2, 0.f);
        for (int o = ORDERS; o > 0; --o) {
            float z1 = 0;
            for (size_t i = 0; i < sum.size(); ++i) { z1 = (sum[i] + met[c][size_t(o)][i]) * (1 - soft) + z1 * soft; sum[i] = z1; }
        }
        for (int i = 0; i < reach; ++i) r.side[c][size_t(i)] += sum[size_t(i)];
    }
    const float level = std::sqrt(4 * PI * SPEED / (volume * sr)) * 0.62f * late;     // 0.62: what the microphones hear of all directions
    for (size_t c = 0; c < 2; ++c) addTail(r.side[c], sr, c ? 0x9E3779B9u : 0x51F15EEDu, times, level, mixing * 0.35f, mixing);
}

// A row of all-pass filters: the lower a note (or the higher, with a negative factor), the later it comes
inline void disperse(std::vector<float>& v, int filters, float factor, int stretch) {
    std::vector<float> past(size_t(stretch), 0.f);
    for (int f = 0; f < filters; ++f) {
        std::fill(past.begin(), past.end(), 0.f);
        size_t at = 0;
        for (float& x : v) {
            const float y = past[at] - factor * x;
            past[at] = x + factor * y;
            x = y;
            if (++at == past.size()) at = 0;
        }
    }
}

inline void addSpring(Response& r, const Shape& s, float sr, const std::array<float, 4>& times) {
    // Two springs a side, that answer again and again; under 5 kHz they behave as a row of all-pass filters
    static constexpr float delays[2][2] = { { 0.0371f, 0.0463f }, { 0.0407f, 0.0439f } };
    const int stretch = std::max(1, int(std::lround(sr / 11000)));
    for (size_t c = 0; c < 2; ++c)
        for (size_t k = 0; k < 2; ++k) {
            const float delay = delays[c][k] * (0.6f + 0.4f * s.size);
            const int step = std::max(1, int(delay * sr)), n = r.samples();
            const int filters = 26;
            const float back = -std::exp(-6.9078f * 2 * delay / times[1]);
            // The way there and back, once: then again on what came back
            std::vector<float> echo(size_t(std::min(n, int(sr * 0.25f))), 0.f);
            echo[0] = 1;
            const float soft = std::exp(-dsp::TWO_PI * (1800 + 3400 * std::min(1.f, times[3] / times[1] * 2)) / sr);
            float gain = 1, at = float(step);
            for (int trip = 0; trip < 60 && at < float(n) && std::abs(gain) > 1e-3f; ++trip) {
                if (trip < 14) {
                    disperse(echo, trip ? filters : filters / 2, 0.62f, stretch);
                    float z1 = 0;
                    for (float& x : echo) { z1 = x * (1 - soft) + z1 * soft; x = z1; }
                }
                for (int i = 0; i < int(echo.size()) && int(at) + i < n; ++i) r.side[c][size_t(int(at) + i)] += echo[size_t(i)] * gain;
                gain *= back;
                at += float(2 * step);
            }
        }
}

// Longer or shorter as if the place were bigger or smaller, dying faster or slower
inline void addRecording(Response& r, const Recording& own, const Shape& s, float sr) {
    const int n = own.samples();
    if (n < 2) { for (auto& c : r.side) c[0] = 1; return; }     // no file yet: the sound as it is
    // The silence before the sound arrives is left out
    float most = 0;
    for (const auto& c : own.side) for (const float v : c) most = std::max(most, std::abs(v));
    int begin = 0;
    while (begin < n - 1 && std::max(std::abs(own.side[0][size_t(begin)]), std::abs(own.side[1][size_t(begin)])) < most * 0.01f) ++begin;
    // How fast it dies by itself
    double all = 0, left = 0;
    for (int i = begin; i < n; ++i) all += double(own.side[0][size_t(i)]) * own.side[0][size_t(i)] + double(own.side[1][size_t(i)]) * own.side[1][size_t(i)];
    int from = n, to = n;
    for (int i = n; i-- > begin;) {
        left += double(own.side[0][size_t(i)]) * own.side[0][size_t(i)] + double(own.side[1][size_t(i)]) * own.side[1][size_t(i)];
        if (left < all * 0.003) to = i;
        if (left < all * 0.3) from = i;
    }
    const float step = own.sampleRate / sr / s.size, dies = std::max(0.02f, 3 * float(to - from) / own.sampleRate * s.size);
    const float slope = 6.9078f * (1 / s.decay - 1) / dies;
    dsp::Biquad tilt;
    for (size_t c = 0; c < 2; ++c) {
        const auto& x = own.side[c];
        tilt.set(dsp::Biquad::HighShelf, sr, 3000, 0.6f, (s.brightness - 0.5f) * 24);
        tilt.reset();
        const auto at = [&](int i) { return i >= 0 && i < n ? x[size_t(i)] : 0.f; };
        for (int i = 0; i < r.samples(); ++i) {
            const double p = begin + double(i) * step;
            const int k = int(p);
            if (k >= n) break;
            const float f = float(p - k), a = at(k - 1), b = at(k), d = at(k + 1), e = at(k + 2);
            const float v = b + 0.5f * f * (d - a + f * (2 * a - 5 * b + 4 * d - e + f * (3 * (b - d) + e - a)));      // Hermite
            const float t = float(i) / sr;
            const float place = t < 0.08f ? 1.5f - s.distance : 0.5f + s.distance;
            r.side[c][size_t(i)] = tilt.process(v * std::exp(-slope * (slope > 0 ? t : std::min(t, dies))) * place);
        }
    }
}

} // namespace detail

inline std::array<float, 4> decays(const Shape& s) {
    const Place& p = PLACES[std::clamp(s.place, 0, PLACE_COUNT - 1)];
    const float base = p.decay * s.decay * (p.kind == Kind::Room ? std::sqrt(std::max(0.1f, s.size)) : 1.f);
    const float bright = s.brightness * 2;      // 1: as the place is
    const auto at = [&](float ratio, float power) { return std::clamp(base * ratio * std::pow(bright * 0.75f + 0.25f, power), 0.03f, LONGEST * 0.95f); };
    return { at(p.low, 0), at(1, 0), at(p.high, 0.8f), at(p.air, 1.5f) };
}

// With the direct sound left out, and the same energy whatever the place
inline Response respond(const Shape& s, float sr, const Recording& own = {}) {
    [[maybe_unused]] const dsp::NoDenormals quick;
    const Place& p = PLACES[std::clamp(s.place, 0, PLACE_COUNT - 1)];
    const auto times = decays(s);
    const float longest = *std::max_element(times.begin(), times.end());
    const float seconds = p.kind == Kind::Own ? std::min(LONGEST, float(own.samples()) / own.sampleRate * s.size)
                        : p.kind == Kind::Reverse || p.kind == Kind::Gated ? std::min(LONGEST, p.decay * s.decay + 0.05f) : std::min(LONGEST, longest * 1.05f + 0.12f);
    Response r;
    for (auto& c : r.side) c.assign(size_t(std::max(64.f, seconds * sr)), 0.f);
    switch (p.kind) {
    case Kind::Room: detail::addRoom(r, p, s, sr, times); break;
    case Kind::Plate:
        for (size_t c = 0; c < 2; ++c) {
            detail::addTail(r.side[c], sr, c ? 0xA5A5F00Du : 0x0BADCAFEu, times, 1.f, 0.0005f, 0.001f + 0.02f * s.distance * s.size);
            detail::disperse(r.side[c], int(6 + 10 * s.size), 0.5f, std::max(1, int(sr / 24000)));
        }
        break;
    case Kind::Spring: detail::addSpring(r, s, sr, times); break;
    case Kind::Own: detail::addRecording(r, own, s, sr); break;
    case Kind::Reverse:
    case Kind::Gated: {
        const float length = p.decay * s.decay;
        for (size_t c = 0; c < 2; ++c) {
            std::array<float, 4> steady;        // the envelope is made below
            for (size_t b = 0; b < 4; ++b) steady[b] = 60 * times[b] / times[1];
            detail::addTail(r.side[c], sr, c ? 0x5EEDBEEFu : 0x1CEB00DAu, steady, 1.f, 0, 0.002f);
            float z1 = 0;
            for (size_t i = 0; i < r.side[c].size(); ++i) {
                const float t = float(i) / sr / length;
                const float end = std::clamp((1 - t) * length / 0.012f, 0.f, 1.f);      // closed in 12 ms
                const float shape = p.kind == Kind::Reverse ? std::pow(std::min(t, 1.f), 1.5f + s.distance * 2) : std::exp(-(1.5f - s.distance) * t);
                // Brighter as it gets louder, or the other way round
                const float open = p.kind == Kind::Reverse ? std::min(t, 1.f) : 1 - 0.6f * std::min(t, 1.f);
                const float soft = std::exp(-dsp::TWO_PI * (600 + (2000 + 14000 * s.brightness) * open) / sr);
                z1 = r.side[c][i] * (1 - soft) + z1 * soft;
                r.side[c][i] = z1 * shape * end;
            }
        }
        break;
    }
    }
    // The end is closed gently, and what is under hearing does not eat the headroom
    for (auto& side : r.side) {
        dsp::Biquad rumble;
        rumble.set(dsp::Biquad::HighPass, sr, 25, 0.7071f);
        const int n = int(side.size()), fade = std::min(n / 4, int(0.03f * sr));
        double energy = 0;
        for (int i = 0; i < n; ++i) {
            float v = rumble.process(side[size_t(i)]);
            if (i >= n - fade) v *= float(n - 1 - i) / float(std::max(1, fade));
            side[size_t(i)] = v;
            energy += double(v) * v;
        }
        const float gain = float(1 / std::sqrt(std::max(1e-12, energy)));
        for (float& v : side) v *= gain;
    }
    return r;
}

} // namespace halfstar::places
