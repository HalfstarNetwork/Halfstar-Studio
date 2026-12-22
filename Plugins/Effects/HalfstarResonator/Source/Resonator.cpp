// Part of Halfstar Studio. Licensed under the Apache License 2.0, see LICENSE.
// Halfstar Resonator — VST3 plugin built with the Halfstar Plugin Kit.
//
// Whatever comes in strikes a row of strings, tubes or metal bars, tuned to a chord of the key. A
// string is a delay as long as one turn of its note, fed back through a filter that dulls it (Karplus
// and Strong, 1983); a tube turns the sound upside down at its closed end, so that every other
// harmonic is missing; a bar is a few modes that are not in tune with each other.
#include "halfstar/kit/Dsp.h"
#include "halfstar/kit/Vst3Plugin.h"

#include <array>
#include <cmath>

namespace halfstar::plugins {

using namespace halfstar::dsp;

namespace ResonatorP { enum { Body, Decay, Brightness, Place, Hits, Key, Scale, Notes, Step, Octave, Glide, Detune, Spread, Output, Mix, Count }; }

static const kit::ParamTable& table() {
    using namespace kit;
    static const ParamTable t = {
        C("Body", { "Strings", "Tubes", "Metal" }, 0, "Body"),
        P("Decay", 0.1f, 20, 2.5f, Kind::Log, "s", "Body"),
        P("Brightness", 0, 1, 0.6f, Kind::Linear, "%", "Body"),
        P("Struck at", 0, 1, 0.4f, Kind::Linear, "%", "Body"),
        P("Hits only", 0, 1, 0, Kind::Linear, "%", "Body"),
        C("Key", { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 0, "Notes"),
        C("Scale", { "Major", "Minor", "Harmonic minor", "Major pentatonic", "Minor pentatonic", "Dorian", "Phrygian" }, 1, "Notes"),
        C("Notes", { "One note", "Octaves", "Fifths", "Chord", "Open chord", "Seventh chord", "The whole scale" }, 4, "Notes"),
        P("Step", 1, 7, 1, Kind::Int, "", "Notes"),
        P("Octave", 1, 7, 4, Kind::Int, "", "Notes"),
        P("Glide", 0, 1, 0.04f, Kind::Linear, "s", "Notes"),
        P("Detune", 0, 1, 0.25f, Kind::Linear, "%", "Output"),
        P("Spread", 0, 1, 0.7f, Kind::Linear, "%", "Output"),
        P("Output", -24, 12, 0, Kind::Linear, "dB", "Output"),
        P("Mix", 0, 1, 0.5f, Kind::Linear, "%", "Output"),
    };
    return t;
}

class Resonator : public kit::Processor {
    static constexpr int NOTES = 8, STRINGS = NOTES * 2, MODES = 5, PART = 16;
    struct String {
        std::vector<float> line;
        float length = 0, wanted = 0;       // samples of one turn
        float back = 0, dull = 0, low = 0;  // what is fed back, and through what
        float pick = 0;                     // how far the second place it is heard from is
        float in = 0, left = 0, right = 0;
        float hz = 0;
        std::array<float, MODES> re {}, im {}, c {}, s {}, much {};
    };
    float sr = 48000;
    std::array<String, STRINGS> strings;
    int at = 0, size = 0;
    int body = -1;
    Biquad deep[2];
    float fast = 0, slow = 0, loud = 0;
    Smoothed mix, gain;
    bool first = true;

    static int noteOf(int step, int key, int scale, bool whole) {
        static const std::vector<int> scales[] = {
            { 0, 2, 4, 5, 7, 9, 11 }, { 0, 2, 3, 5, 7, 8, 10 }, { 0, 2, 3, 5, 7, 8, 11 },
            { 0, 2, 4, 7, 9 }, { 0, 3, 5, 7, 10 }, { 0, 2, 3, 5, 7, 9, 10 }, { 0, 1, 3, 5, 7, 8, 10 } };
        // Five notes are not enough for a chord: it takes those of the scale they come from
        if (!whole) scale = scale == 3 ? 0 : scale == 4 ? 1 : scale;
        const auto& s = scales[std::clamp(scale, 0, 6)];
        const int n = int(s.size());
        return key + s[size_t(step % n)] + 12 * (step / n);
    }

    void tune(const float* p) {
        using namespace ResonatorP;
        static const std::vector<int> chords[] = { { 0 }, { 0, 7, 14 }, { 0, 4, 7, 11, 14 }, { 0, 2, 4, 7 }, { 0, 4, 9, 14 }, { 0, 2, 4, 6 }, { 0, 1, 2, 3, 4, 5, 6, 7 } };
        const int kind = std::clamp(int(p[Body] + 0.5f), 0, 2);
        if (kind != body) { silence(); body = kind; }
        const int which = std::clamp(int(p[Notes] + 0.5f), 0, 6), step = std::clamp(int(p[Step] + 0.5f), 1, 7) - 1;
        const auto& chord = chords[which];
        const int count = int(chord.size());
        const float bright = std::clamp(p[Brightness], 0.f, 1.f), place = 0.03f + 0.47f * p[Place];
        const float share = std::pow(float(count), -0.5f) * 0.7071f;
        for (int i = 0; i < STRINGS; ++i) {
            String& s = strings[size_t(i)];
            const int note = i / 2, side = i % 2 ? 1 : -1;
            if (note >= count) { s.in = 0; continue; }     // what it plays dies by itself
            const float cents = float(side) * p[Detune] * (4 + 1.5f * float(note % 3));
            const float hz = std::min(midiToHz(float(noteOf(chord[size_t(note)] + step, int(p[Key] + 0.5f), int(p[Scale] + 0.5f), which == 6) + 12 * int(p[Octave] + 0.5f)) + cents / 100), sr * 0.2f);
            // Each note leans to its side, and its two strings away from each other
            const float pan = p[Spread] * std::clamp(float(side) * 0.7f + (count > 1 ? 0.6f * (note % 2 ? 1.f : -1.f) * float(note + 1) / float(count) : 0.f), -1.f, 1.f);
            s.left = std::sqrt(0.5f * (1 - pan)) * 1.4142f;
            s.right = std::sqrt(0.5f * (1 + pan)) * 1.4142f;
            if (body == 2) {
                static constexpr float RATIO[MODES] = { 1, 2.756f, 5.404f, 8.933f, 13.345f };
                s.in = share;
                for (int m = 0; m < MODES; ++m) {
                    const float f = hz * RATIO[m], time = p[Decay] / (1 + float(m) * (2.2f - 1.8f * bright));
                    if (f > sr * 0.42f) { s.much[size_t(m)] = 0; s.c[size_t(m)] = s.s[size_t(m)] = 0; continue; }
                    const float keep = std::pow(10.f, -3 / (time * sr)), w = TWO_PI * f / sr;
                    s.c[size_t(m)] = keep * std::cos(w);
                    s.s[size_t(m)] = keep * std::sin(w);
                    // Where the bar is struck: some of its modes do not hear it
                    s.much[size_t(m)] = std::sqrt(1 - keep * keep) * 1.4142f * (0.25f + 0.75f * std::abs(std::cos(PI * place * float(m)))) * std::pow(0.35f + 0.6f * bright, float(m));
                }
                s.hz = hz;
                continue;
            }
            const float turn = sr / hz * (body == 1 ? 0.5f : 1.f), w = TWO_PI * hz / sr;
            // A high note goes through the filter more often: it is dulled less each time
            s.dull = (0.7f * (1 - bright) * (1 - bright) + 0.01f) * std::min(1.f, 90000 / (hz * hz));
            // The filter is late too, and takes some of the note itself: both are given back
            const float late = std::atan2(s.dull * std::sin(w), 1 - s.dull * std::cos(w)) / w;
            const float kept = (1 - s.dull) / std::sqrt(1 - 2 * s.dull * std::cos(w) + s.dull * s.dull);
            const float back = std::min(0.99995f, std::pow(10.f, -3 * turn / (p[Decay] * sr)) / kept);
            s.back = body == 1 ? -back : back;
            s.in = share * std::pow(1 - back * back, 0.4f);
            s.wanted = std::max(4.f, turn - late);
            s.pick = place;
            if (s.length <= 0 || p[Glide] <= 0 || first) s.length = s.wanted;
            s.hz = hz;
        }
    }
    void silence() {
        for (auto& s : strings) {
            std::fill(s.line.begin(), s.line.end(), 0.f);
            s.low = 0;
            s.length = 0;
            s.re.fill(0);
            s.im.fill(0);
        }
    }
    static float read(const std::vector<float>& line, int mask, int at, float late) {
        const int whole = int(late);
        const float f = late - float(whole);
        const float a = line[size_t((at - whole + 1) & mask)], b = line[size_t((at - whole) & mask)], c = line[size_t((at - whole - 1) & mask)], d = line[size_t((at - whole - 2) & mask)];
        // Lagrange: it never gives back more than it was given
        const float x = f + 1, x1 = f, x2 = f - 1, x3 = f - 2;
        return -a * x1 * x2 * x3 / 6 + b * x * x2 * x3 / 2 - c * x * x1 * x3 / 2 + d * x * x1 * x2 / 6;
    }

public:
    void prepare(float s) override {
        sr = s;
        size = 1;
        while (float(size) < sr / 15 + 8) size *= 2;       // C1 is 16.35 Hz
        for (auto& x : strings) x.line.assign(size_t(size), 0.f);
        for (auto& d : deep) d.set(Biquad::HighPass, sr, 25, 0.7f);
        mix.setTime(sr);
        gain.setTime(sr);
        reset();
    }
    void reset() override {
        silence();
        for (auto& d : deep) d.reset();
        at = 0;
        fast = slow = loud = 0;
        body = -1;
        first = true;
    }
    void process(float* L, float* R, int n, const float* p, const kit::ProcessContext&, const kit::NoteEvent*, int) override {
        using namespace ResonatorP;
        const NoDenormals quick;
        tune(p);
        mix.target = p[Mix];
        gain.target = dbToGain(p[Output]);
        if (first) { mix.reset(p[Mix]); gain.reset(gain.target); }
        first = false;
        const float move = p[Glide] <= 0 ? 1.f : 1 - std::exp(-4 / (p[Glide] * sr));
        const float up = 1 - std::exp(-1 / (0.0008f * sr)), down = std::exp(-1 / (0.03f * sr)), calm = 1 - std::exp(-1 / (0.06f * sr)), rest = std::exp(-1 / (0.25f * sr));
        const int mask = size - 1;
        std::array<float, PART> in, l, r;
        for (int from = 0; from < n; from += PART) {
            const int many = std::min(PART, n - from);
            for (int i = 0; i < many; ++i) {
                float x = deep[0].process(0.5f * (L[from + i] + R[from + i]));
                const float a = std::abs(x);
                fast = a > fast ? fast + (a - fast) * up : fast * down;
                slow += (fast - slow) * calm;
                if (p[Hits] > 0) x *= 1 - p[Hits] * (1 - std::clamp((fast - slow * 1.25f) / (slow * 0.75f + 1e-5f), 0.f, 1.f));
                in[size_t(i)] = x;
            }
            l.fill(0);
            r.fill(0);
            for (auto& s : strings) {
                if (s.hz <= 0) continue;
                if (body == 2) {
                    std::array<float, PART> heard {};
                    for (size_t m = 0; m < MODES; ++m) {
                        if (s.much[m] <= 0) continue;
                        float re = s.re[m], im = s.im[m];
                        const float c = s.c[m], k = s.s[m], much = s.much[m] * s.in;
                        for (int i = 0; i < many; ++i) {
                            const float next = re * c - im * k + in[size_t(i)] * much;
                            im = re * k + im * c;
                            re = next;
                            heard[size_t(i)] += im;
                        }
                        s.re[m] = re;
                        s.im[m] = im;
                    }
                    for (int i = 0; i < many; ++i) { l[size_t(i)] += heard[size_t(i)] * s.left; r[size_t(i)] += heard[size_t(i)] * s.right; }
                    continue;
                }
                float length = s.length, low = s.low;
                for (int i = 0; i < many; ++i) {
                    length += (s.wanted - length) * move;
                    const int now = at + i;
                    const float y = read(s.line, mask, now, length);
                    low = y + (low - y) * s.dull;
                    s.line[size_t(now & mask)] = in[size_t(i)] * s.in + low * s.back;
                    const float heard = 0.7071f * (y - read(s.line, mask, now, std::max(2.f, length * s.pick)));
                    l[size_t(i)] += heard * s.left;
                    r[size_t(i)] += heard * s.right;
                }
                s.length = length;
                s.low = low;
            }
            at = (at + many) & mask;
            for (int i = 0; i < many; ++i) {
                float a = l[size_t(i)], b = r[size_t(i)];
                // A sound that is in tune with the strings makes them ring much louder than another
                loud = std::max(std::max(std::abs(a), std::abs(b)), loud * rest);
                const float g = gain.next() * (loud > 0.7f ? 0.7f / loud : 1.f), m = mix.next();
                a *= g;
                b *= g;
                const float dry = std::min(1.f, 2 * (1 - m)), wet = std::min(1.f, 2 * m);      // both whole in the middle
                L[from + i] = L[from + i] * dry + a * wet;
                R[from + i] = R[from + i] * dry + b * wet;
            }
        }
    }
};

} // namespace halfstar::plugins

HALFSTAR_PLUGIN_MODULE({ halfstar::kit::PluginDefinition {
    "Halfstar Resonator", "Fx|Reverb", { 0x3B7D05E9, 0x91C64A2F, 0xA85E13D7, 0x6F20B9C4 }, false, false, "",
    [] () -> const halfstar::kit::ParamTable& { return halfstar::plugins::table(); },
    [] { return std::unique_ptr<halfstar::kit::Processor>(new halfstar::plugins::Resonator()); } } })
